import { createServer } from "node:http";
import { randomBytes } from "node:crypto";
import { sql } from "./db.mjs";

const PORT = Number(process.env.PORT || 8787);
const MOST = 512 * 1024;
const ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";

function page(body) {
  return `<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Логи Sensus TV</title>
<style>
body { font-family: sans-serif; max-width: 36rem; margin: 2rem auto; padding: 0 1rem; background: #111; color: #eee; }
input, button { font-size: 1.2rem; padding: 0.4rem 0.6rem; }
a { color: #8cb4ff; }
.err { color: #f0a0a0; }
</style>
</head>
<body>
<h1>Логи Sensus TV</h1>
<p>Введите код с экрана машины. Скачиваются view.log и view.1.log как есть.</p>
${body}
</body>
</html>`;
}

function escapeHtml(text) {
  return String(text).replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
}

function readBody(req, limit) {
  return new Promise((resolve, reject) => {
    const chunks = [];
    let n = 0;
    req.on("data", (chunk) => {
      n += chunk.length;
      if (n > limit) {
        reject(new Error("too large"));
        req.destroy();
        return;
      }
      chunks.push(chunk);
    });
    req.on("end", () => resolve(Buffer.concat(chunks)));
    req.on("error", reject);
  });
}

function parseDrop(buf) {
  if (buf.length < 12 || buf.subarray(0, 4).toString() !== "STV1") return null;
  const nowN = buf.readUInt32BE(4);
  if (nowN > MOST || 8 + nowN + 4 > buf.length) return null;
  const beforeAt = 8 + nowN;
  const beforeN = buf.readUInt32BE(beforeAt);
  if (beforeN > MOST || beforeAt + 4 + beforeN !== buf.length) return null;
  return {
    now: buf.subarray(8, 8 + nowN),
    before: buf.subarray(beforeAt + 4),
  };
}

function newCode() {
  const bytes = randomBytes(8);
  let code = "";
  for (let i = 0; i < 8; i++) code += ALPHABET[bytes[i] % ALPHABET.length];
  return code;
}

function send(res, status, type, body, headers = {}) {
  res.writeHead(status, { "content-type": type, "cache-control": "no-store", ...headers });
  res.end(body);
}

async function dropOf(code) {
  if (!/^[A-Z2-9]{8}$/.test(code)) return null;
  const rows = await sql(
    "select view_log, view_1_log from log_drops where code = $1 and created_at > now() - interval '48 hours'",
    [code],
  );
  return rows[0] || null;
}

const server = createServer(async (req, res) => {
  try {
    const url = new URL(req.url || "/", "http://receiver");
    if (req.method === "GET" && url.pathname === "/") {
      const code = (url.searchParams.get("code") || "").toUpperCase();
      if (!code) {
        send(res, 200, "text/html; charset=utf-8", page(`<form method="get"><input name="code" maxlength="8" autocomplete="off"> <button>Открыть</button></form>`));
        return;
      }
      const row = await dropOf(code);
      if (!row) {
        send(res, 404, "text/html; charset=utf-8", page(`<p class="err">Код не найден или уже истёк.</p><p><a href="/">Другой код</a></p>`));
        return;
      }
      const safe = escapeHtml(code);
      send(res, 200, "text/html; charset=utf-8", page(
        `<p>Код ${safe}</p>
         <p><a href="/file/${safe}/view.log">view.log</a> (${row.view_log.length} байт)</p>
         <p><a href="/file/${safe}/view.1.log">view.1.log</a> (${row.view_1_log.length} байт)</p>`,
      ));
      return;
    }
    const file = url.pathname.match(/^\/file\/([A-Z2-9]{8})\/(view\.log|view\.1\.log)$/);
    if (req.method === "GET" && file) {
      const row = await dropOf(file[1]);
      if (!row) {
        send(res, 404, "text/plain; charset=utf-8", "not found");
        return;
      }
      const data = file[2] === "view.log" ? row.view_log : row.view_1_log;
      send(res, 200, "application/octet-stream", data, {
        "content-disposition": `attachment; filename="${file[2]}"`,
      });
      return;
    }
    if (req.method === "POST" && url.pathname === "/api/logs") {
      const buf = await readBody(req, 12 + MOST * 2);
      const drop = parseDrop(buf);
      if (!drop) {
        send(res, 400, "application/json", JSON.stringify({ error: "bad body" }));
        return;
      }
      await sql("delete from log_drops where created_at < now() - interval '48 hours'");
      let code = "";
      for (let i = 0; i < 8 && !code; i++) {
        const candidate = newCode();
        try {
          await sql("insert into log_drops (code, view_log, view_1_log) values ($1, $2, $3)", [candidate, drop.now, drop.before]);
          code = candidate;
        } catch (error) {
          if (!String(error.message || error).includes("duplicate") && !String(error.code || "").includes("23505")) throw error;
        }
      }
      if (!code) {
        send(res, 503, "application/json", JSON.stringify({ error: "no code" }));
        return;
      }
      send(res, 200, "application/json", JSON.stringify({ code }));
      return;
    }
    send(res, 404, "text/plain; charset=utf-8", "not found");
  } catch (error) {
    send(res, 500, "text/plain; charset=utf-8", "error");
  }
});

server.listen(PORT, "0.0.0.0", () => {
  console.log(`logs receiver on ${PORT}`);
});
