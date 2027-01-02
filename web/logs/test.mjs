import { spawn } from "node:child_process";
import { createHash } from "node:crypto";
import { setTimeout as sleep } from "node:timers/promises";

const port = 8791;
const child = spawn(process.execPath, ["server.mjs"], {
  env: { ...process.env, PORT: String(port), DATABASE_URL: "", CURSOR_APP_ID: "", NODE_ENV: "test" },
  stdio: ["ignore", "pipe", "pipe"],
});
let out = "";
child.stdout.on("data", (c) => { out += c; });
child.stderr.on("data", (c) => { out += c; });

function envelope(now, before) {
  const a = Buffer.from(now);
  const b = Buffer.from(before);
  const buf = Buffer.alloc(12 + a.length + b.length);
  buf.write("STV1", 0);
  buf.writeUInt32BE(a.length, 4);
  a.copy(buf, 8);
  buf.writeUInt32BE(b.length, 8 + a.length);
  b.copy(buf, 12 + a.length);
  return buf;
}

try {
  for (let i = 0; i < 50 && !out.includes("logs receiver"); i++) await sleep(100);
  const now = "now-bytes\n% not json\n";
  const before = "before-bytes\n";
  const posted = await fetch(`http://127.0.0.1:${port}/api/logs`, {
    method: "POST",
    headers: { "content-type": "application/octet-stream" },
    body: envelope(now, before),
  });
  if (posted.status !== 200) throw new Error(`post ${posted.status} ${await posted.text()}`);
  const { code } = await posted.json();
  if (!/^[A-Z2-9]{8}$/.test(code)) throw new Error("code format");
  const page = await fetch(`http://127.0.0.1:${port}/?code=${code}`);
  const html = await page.text();
  if (page.status !== 200 || !html.includes("view.log") || !html.includes("view.1.log")) throw new Error("page");
  const gotNow = Buffer.from(await (await fetch(`http://127.0.0.1:${port}/file/${code}/view.log`)).arrayBuffer());
  const gotBefore = Buffer.from(await (await fetch(`http://127.0.0.1:${port}/file/${code}/view.1.log`)).arrayBuffer());
  if (gotNow.toString() !== now || gotBefore.toString() !== before) throw new Error("bytes changed");
  const missing = await fetch(`http://127.0.0.1:${port}/?code=ZZZZZZZZ`);
  if (missing.status !== 404) throw new Error("missing code");
  let limited = 0;
  for (let i = 0; i < 5; i++) {
    const again = await fetch(`http://127.0.0.1:${port}/api/logs`, {
      method: "POST",
      headers: { "content-type": "application/octet-stream" },
      body: envelope(now, before),
    });
    if (again.status === 429) limited++;
    else if (again.status !== 200) throw new Error(`extra post ${again.status}`);
  }
  if (!limited) throw new Error("upload limit did not refuse a burst");
  const counted = await fetch(`http://127.0.0.1:${port}/api/drop-count`);
  const countBody = await counted.json();
  if (counted.status !== 200 || !Number.isInteger(countBody.n) || countBody.n < 1) throw new Error("count");
  const cleared = await fetch(`http://127.0.0.1:${port}/api/drops/clear`, { method: "POST" });
  const clearBody = await cleared.json();
  if (cleared.status !== 200 || clearBody.cleared !== true || clearBody.after !== 0) throw new Error("clear");
  const againCount = await fetch(`http://127.0.0.1:${port}/api/drop-count`);
  const againBody = await againCount.json();
  if (againCount.status !== 200 || againBody.n !== 0) throw new Error("empty");
  const second = await fetch(`http://127.0.0.1:${port}/api/drops/clear`, { method: "POST" });
  const secondBody = await second.json();
  if (second.status !== 200 || secondBody.cleared !== false || secondBody.after !== 0) throw new Error("second clear");
  const form = await fetch(`http://127.0.0.1:${port}/`);
  const formHtml = await form.text();
  if (form.status !== 200 || !formHtml.includes('name="code"')) throw new Error("form");
  console.log("receiver ok", createHash("sha256").update(gotNow).digest("hex").slice(0, 8));
} finally {
  child.kill("SIGTERM");
}
