create table if not exists log_drops (
  code text primary key,
  view_log bytea not null,
  view_1_log bytea not null,
  created_at timestamptz not null default now()
);
