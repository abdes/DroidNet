local script = oxygen.script {}

local benchmarks = {}

-- Adds `run(count)`, which does something `count` times. With `per_frame`, it
-- does it so many times in each frame.
local function bench(name, run, per_frame)
  table.insert(benchmarks, { name = name, run = run, per_frame = per_frame })
end

function script.on_start(_self)
  oxygen.events.emit("bench.add", { module = "Core", benchmarks = benchmarks },
    { phase = "gameplay" })
end

bench("empty loop", function(count)
  for _ = 1, count do
  end
end)

local app, events, hash = oxygen.app, oxygen.events, oxygen.hash
local m, time, uuid = oxygen.math, oxygen.time, oxygen.uuid

-- app, time and conventions

bench("app.name", function(count)
  for _ = 1, count do
    local _ = app.name
  end
end)
bench("app.target_fps", function(count)
  for _ = 1, count do
    local _ = app.target_fps
  end
end)
bench("time.delta_seconds", function(count)
  for _ = 1, count do
    local _ = time.delta_seconds
  end
end)
bench("time.is_paused", function(count)
  for _ = 1, count do
    local _ = time.is_paused
  end
end)
bench("conventions.world.up", function(count)
  for _ = 1, count do
    local _ = oxygen.conventions.world.up
  end
end)

-- math

local v, w = vector.create(1, 2, 3), vector.create(4, 5, 6)
local vec4 = m.vec4(1, 2, 3, 4)
local q = m.quat_from_euler_xyz(0.1, 0.2, 0.3)
local mat = m.mat4_trs(v, q, vector.create(1, 1, 1))

bench("math.normalize_angle_rad(n)", function(count)
  for _ = 1, count do
    m.normalize_angle_rad(7)
  end
end)
bench("math.is_finite(vector)", function(count)
  for _ = 1, count do
    m.is_finite(v)
  end
end)
bench("math.near_equal(n, n)", function(count)
  for _ = 1, count do
    m.near_equal(1, 2)
  end
end)
bench("math.near_equal(vector, vector)", function(count)
  for _ = 1, count do
    m.near_equal(v, w)
  end
end)
bench("math.near_equal(Mat4, Mat4)", function(count)
  for _ = 1, count do
    m.near_equal(mat, mat)
  end
end)
bench("math.vec4(x, y, z, w)", function(count)
  for _ = 1, count do
    m.vec4(1, 2, 3, 4)
  end
end)
bench("Vec4.x", function(count)
  for _ = 1, count do
    local _ = vec4.x
  end
end)
bench("math.quat_from_euler_xyz(x, y, z)", function(count)
  for _ = 1, count do
    m.quat_from_euler_xyz(0.1, 0.2, 0.3)
  end
end)
bench("Quat.x", function(count)
  for _ = 1, count do
    local _ = q.x
  end
end)
bench("Quat * Quat", function(count)
  for _ = 1, count do
    local _ = q * q
  end
end)
bench("Quat * vector", function(count)
  for _ = 1, count do
    local _ = q * v
  end
end)
bench("-Quat", function(count)
  for _ = 1, count do
    local _ = -q
  end
end)
bench("Quat == Quat", function(count)
  local other = -(-q)
  for _ = 1, count do
    local _ = q == other
  end
end)
bench("math.mat4_trs(vector, Quat, vector)", function(count)
  for _ = 1, count do
    m.mat4_trs(v, q, w)
  end
end)
bench("Mat4 * Mat4", function(count)
  for _ = 1, count do
    local _ = mat * mat
  end
end)
bench("math.mat4_transform_point(Mat4, vector)", function(count)
  for _ = 1, count do
    m.mat4_transform_point(mat, v)
  end
end)

-- hash and uuid

local part = hash.hash64("oxygen")
local id = uuid.new()
local text = tostring(id)

bench("hash.hash64(string)", function(count)
  for _ = 1, count do
    hash.hash64("oxygen")
  end
end)
bench("hash.combine64(Hash, string)", function(count)
  for _ = 1, count do
    hash.combine64(part, "engine")
  end
end)
bench("uuid.new()", function(count)
  for _ = 1, count do
    uuid.new()
  end
end)
bench("tostring(Uuid)", function(count)
  for _ = 1, count do
    tostring(id)
  end
end)
bench("uuid.from_string(string)", function(count)
  for _ = 1, count do
    uuid.from_string(text)
  end
end)

-- events, param and log

local function ignore() end
local listener = events.on("bench.heard", ignore)

bench("events.listener_count(event)", function(count)
  for _ = 1, count do
    events.listener_count("bench.heard")
  end
end)
bench("events.stats(event)", function(count)
  for _ = 1, count do
    events.stats("bench.heard")
  end
end)
bench("EventConnection.connected", function(count)
  for _ = 1, count do
    local _ = listener.connected
  end
end)
bench("events.emit(event, payload, options)", function(count)
  -- In a phase that has been, so each frame hears those of the one before.
  local options = { phase = "frame_start" }
  for _ = 1, count do
    events.emit("bench.unheard", 1, options)
  end
end, 20000)
bench("param.float(options)", function(count)
  local options = { default = 1 }
  for _ = 1, count do
    oxygen.param.float(options)
  end
end)
-- A release does not write this level, so the disk has no part in it.
bench("log.trace(text, n)", function(count)
  for _ = 1, count do
    oxygen.log.trace("bench", 1)
  end
end)

return script
