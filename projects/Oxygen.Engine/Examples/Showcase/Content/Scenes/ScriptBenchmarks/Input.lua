-- Benchmarks of `Scripting/Api/Input`. `measure.lua` runs them.
local script = oxygen.script {}

local benchmarks = {}

-- Adds `run(count)`, which does something `count` times.
local function bench(name, run)
  table.insert(benchmarks, { name = name, run = run })
end

function script.on_start(_self)
  oxygen.events.emit("bench.add", { module = "Input", benchmarks = benchmarks },
    { phase = "gameplay" })
end

bench("Mouse.position", function(count)
  for _ = 1, count do
    local _ = oxygen.input.mouse.position
  end
end)
bench("Mouse.is_over_ui", function(count)
  for _ = 1, count do
    local _ = oxygen.input.mouse.is_over_ui
  end
end)

return script
