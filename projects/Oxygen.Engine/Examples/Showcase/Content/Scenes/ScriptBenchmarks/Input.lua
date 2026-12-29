-- Benchmarks of `Scripting/Api/Input`. `measure.lua` runs them.
local script = oxygen.script {
  params = {
    steer = oxygen.param.asset { kind = "input_action", description = "What is asked" },
    steering = oxygen.param.asset { kind = "input_mapping_context",
      description = "The set of keys that has it" },
  },
}

local benchmarks = {}
local steer, steering

-- Adds `run(count)`, which does something `count` times.
local function bench(name, run)
  table.insert(benchmarks, { name = name, run = run })
end

function script.on_start(self)
  steer, steering = self.params.steer, self.params.steering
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

bench("InputAction.value", function(count)
  for _ = 1, count do
    local _ = steer.value
  end
end)
bench("InputAction.was_triggered", function(count)
  for _ = 1, count do
    local _ = steer.was_triggered
  end
end)
bench("InputContext.is_active", function(count)
  for _ = 1, count do
    local _ = steering.is_active
  end
end)

return script
