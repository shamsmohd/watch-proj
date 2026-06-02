-- ============================================================
--  Graduation Project — Supabase Schema
--  Run this in: Supabase Dashboard → SQL Editor → New Query
-- ============================================================


-- ─── health_metrics ──────────────────────────────────────────────────────────
-- Written by: Flutter app (manual input) + ESP32 watch (automatic readings)
create table if not exists public.health_metrics (
    id                  uuid primary key default gen_random_uuid(),
    user_id             uuid not null references auth.users(id) on delete cascade,

    -- Manually entered in Flutter app
    blood_pressure_sys  integer,          -- mmHg
    blood_pressure_dia  integer,          -- mmHg
    blood_sugar         integer,          -- mg/dL

    -- Written by the watch automatically
    temperature         float,            -- °C  (from GY-906)
    heart_rate          float,            -- bpm (from MAX30102)
    spo2                float,            -- %   (from MAX30102)
    ambient_temp        float,            -- °C  (from GY-906)
    accel_x             float,            -- g   (from MPU-9250)
    accel_y             float,            -- g
    accel_z             float,            -- g
    steps               integer,          -- step count this session

    -- Manually entered in Flutter app
    calories            integer,          -- kcal
    hydration           float,            -- liters
    sleep_hours         integer,          -- hours

    source              text default 'app',  -- 'app' | 'watch'
    created_at          timestamptz default now()
);

-- Index for fast per-user queries ordered by time
create index if not exists health_metrics_user_time
    on public.health_metrics(user_id, created_at desc);

-- Row Level Security — users can only see their own rows
alter table public.health_metrics enable row level security;

create policy "Users can read own health metrics"
    on public.health_metrics for select
    using (auth.uid() = user_id);

create policy "Users can insert own health metrics"
    on public.health_metrics for insert
    with check (auth.uid() = user_id);

create policy "Users can update own health metrics"
    on public.health_metrics for update
    using (auth.uid() = user_id);


-- ─── daily_activity ──────────────────────────────────────────────────────────
-- Written by: Flutter app only
create table if not exists public.daily_activity (
    id              uuid primary key default gen_random_uuid(),
    user_id         uuid not null references auth.users(id) on delete cascade,
    activity_date   date not null default current_date,

    calories        integer default 0,
    calories_goal   integer default 2000,
    carbs           integer default 0,        -- grams
    carbs_goal      integer default 250,
    protein         integer default 0,        -- grams
    protein_goal    integer default 50,
    fat             integer default 0,        -- grams
    fat_goal        integer default 65,
    streak_days     integer default 0,

    updated_at      timestamptz default now(),

    unique(user_id, activity_date)
);

create index if not exists daily_activity_user_date
    on public.daily_activity(user_id, activity_date desc);

alter table public.daily_activity enable row level security;

create policy "Users can read own activity"
    on public.daily_activity for select
    using (auth.uid() = user_id);

create policy "Users can insert own activity"
    on public.daily_activity for insert
    with check (auth.uid() = user_id);

create policy "Users can update own activity"
    on public.daily_activity for update
    using (auth.uid() = user_id);


-- ─── food_scans ──────────────────────────────────────────────────────────────
-- Written by: food_model API server + ESP32-CAM (via food_model API)
create table if not exists public.food_scans (
    id              uuid primary key default gen_random_uuid(),
    user_id         uuid not null references auth.users(id) on delete cascade,
    image_path      text,                     -- path in Supabase Storage 'food-images' bucket
    detections      jsonb,                    -- array of {label, label_ar, calories, protein, carbs, fat}
    total_calories  integer default 0,
    protein_g       float default 0,
    carbs_g         float default 0,
    fat_g           float default 0,
    source          text default 'app',       -- 'app' | 'watch'
    created_at      timestamptz default now()
);

create index if not exists food_scans_user_time
    on public.food_scans(user_id, created_at desc);

alter table public.food_scans enable row level security;

create policy "Users can read own food scans"
    on public.food_scans for select
    using (auth.uid() = user_id);

create policy "Users can insert own food scans"
    on public.food_scans for insert
    with check (auth.uid() = user_id);


-- ─── Allow watch to insert without user session (uses anon key) ──────────────
-- The watch uses the anon key directly (not a logged-in session).
-- These policies allow inserts when user_id matches a valid auth user.
create policy "Anon can insert health metrics with valid user_id"
    on public.health_metrics for insert
    to anon
    with check (
        exists (select 1 from auth.users where id = user_id)
    );

create policy "Anon can insert food scans with valid user_id"
    on public.food_scans for insert
    to anon
    with check (
        exists (select 1 from auth.users where id = user_id)
    );


-- ─── Realtime (enable for Flutter app live updates) ──────────────────────────
-- Run these separately in the SQL editor:
--
--   alter publication supabase_realtime add table public.health_metrics;
--   alter publication supabase_realtime add table public.daily_activity;


-- ─── Storage bucket for food images ──────────────────────────────────────────
-- Create manually in: Supabase Dashboard → Storage → New Bucket
--   Name: food-images
--   Public: false
--   Max file size: 50MB
