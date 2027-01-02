import { readdir, readFile } from "node:fs/promises";
import pg from "pg";

const url = process.env.DATABASE_URL?.trim() ?? "";
const files = (await readdir(new URL("../migrations", import.meta.url)).catch(() => []))
  .filter((f) => f.endsWith(".sql"))
  .sort();
if (url === "" || files.length === 0) {
  console.log("migrate: nothing to do");
  process.exit(0);
}
const client = new pg.Client({ connectionString: process.env.DATABASE_URL_UNPOOLED?.trim() || url });
await client.connect();
try {
  await client.query("set lock_timeout = '60s'");
  await client.query("select pg_advisory_lock(7272741)");
  await client.query(
    "create table if not exists schema_migrations (name text primary key, applied_at timestamptz not null default now())",
  );
  const done = new Set((await client.query("select name from schema_migrations")).rows.map((r) => r.name));
  for (const file of files.filter((f) => !done.has(f))) {
    await client.query("begin");
    try {
      await client.query(await readFile(new URL(`../migrations/${file}`, import.meta.url), "utf8"));
      await client.query("insert into schema_migrations (name) values ($1)", [file]);
      await client.query("commit");
      console.log(`migrate: applied ${file}`);
    } catch (error) {
      await client.query("rollback");
      throw error;
    }
  }
  const pending = await client.query(
    "select done from receiver_ops where name = $1",
    ["clear_log_drops"],
  );
  if (pending.rows[0] && pending.rows[0].done === false) {
    await client.query("begin");
    try {
      const before = await client.query("select count(*)::int as n from log_drops");
      await client.query("delete from log_drops");
      const after = await client.query("select count(*)::int as n from log_drops");
      await client.query(
        "update receiver_ops set done = true, before_n = $1, after_n = $2, at = now() where name = $3 and done = false",
        [before.rows[0]?.n || 0, after.rows[0]?.n || 0, "clear_log_drops"],
      );
      await client.query("commit");
      console.log("migrate: cleared stored drops");
    } catch (error) {
      await client.query("rollback");
      throw error;
    }
  }
} finally {
  await client.end();
}
