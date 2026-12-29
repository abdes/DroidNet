-- Measures what the scripts of the modules send, one benchmark in each frame, and
-- ends the program. `Scripting/Benchmarks/run.py` reads the results.
local script = oxygen.script {}

local kShortest = 40 -- milliseconds that a run has to take, to be exact
local kRuns = 5
local kFirstFrame = 60 -- the scene is loaded, and its shaders too
local kSpreadFrames = 50

local queue = {}
local current = 1 -- in the queue
local frame = 0
local spread = { frames = 0, time = 0 }

-- In milliseconds.
local function now()
  return os.clock() * 1000
end

local function time(run, count)
  local start = now()
  run(count)
  return now() - start
end

-- Nanoseconds for one call of the fastest run.
local function measure(run)
  local count = 1000
  while time(run, count) < kShortest do
    count = count * 2
  end
  local best = math.huge
  for _ = 1, kRuns do
    best = math.min(best, time(run, count))
  end
  return best / count * 1e6
end

-- The same for something that the frame has to clear away: only so many calls in
-- each frame, for many frames. Nothing until all of them are over.
local function measure_spread(benchmark)
  spread.frames = spread.frames + 1
  local took = time(benchmark.run, benchmark.per_frame)
  if spread.frames > 1 then -- the first one makes room
    spread.time = spread.time + took
  end
  if spread.frames <= kSpreadFrames then
    return nil
  end
  local result = spread.time / (kSpreadFrames * benchmark.per_frame) * 1e6
  spread = { frames = 0, time = 0 }
  return result
end

function script.on_start(_self)
  oxygen.events.on("bench.add", function(sent)
    for _, benchmark in sent.benchmarks do
      table.insert(queue, { module = sent.module, name = benchmark.name,
        run = benchmark.run, per_frame = benchmark.per_frame })
    end
  end, { phase = "gameplay" })
end

function script.on_gameplay(_self)
  frame = frame + 1
  if frame <= kFirstFrame then
    return
  end
  local benchmark = queue[current]
  if benchmark then
    local ok, result
    if benchmark.per_frame then
      ok, result = pcall(measure_spread, benchmark)
    else
      ok, result = pcall(measure, benchmark.run)
    end
    if ok and not result then
      return -- it goes on in the next frame
    end
    oxygen.log.info(string.format("BENCH|%s|%s|%s|", benchmark.module,
      benchmark.name, ok and string.format("%.1f", result) or "failed: " .. result))
    current = current + 1
  elseif current == #queue + 1 then
    current = current + 1
    oxygen.log.info("BENCH done")
    oxygen.app:request_stop()
  end
end

return script
