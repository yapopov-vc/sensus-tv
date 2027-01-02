create table if not exists receiver_ops (
  name text primary key,
  done boolean not null default false,
  before_n integer,
  after_n integer,
  at timestamptz
);

insert into receiver_ops (name, done)
values ('clear_log_drops', false)
on conflict (name) do nothing;
