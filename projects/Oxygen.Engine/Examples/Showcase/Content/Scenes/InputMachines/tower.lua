-- Combo: each step adds a block, and the last one makes them fly. Who stops on the way
-- loses the tower.
local Tower = oxygen.script {
  params = {
    action = oxygen.param.asset { kind = "input_action",
      description = "What moves the machine" },
    step_j = oxygen.param.asset { kind = "input_action", description = "The first step" },
    step_k = oxygen.param.asset { kind = "input_action", description = "The second step" },
    step_l = oxygen.param.asset { kind = "input_action", description = "The last step" },
    block_j = oxygen.param.node { description = "Comes with the first step" },
    block_k = oxygen.param.node { description = "Comes with the second step" },
    block_l = oxygen.param.node { description = "Comes with the last step" },
  },
}

local PATIENCE, FLIGHT, GRAVITY = 0.6, 1.1, 9.0
local input = oxygen.input

function Tower:on_start()
  local params = self.params
  self.blocks, self.places = { params.block_j, params.block_k, params.block_l }, {}
  for index, block in self.blocks do
    self.places[index] = block.local_position
  end
  self.count, self.waited, self.flown = 0, 0.0, nil
  for index, step in { params.step_j, params.step_k, params.step_l } do
    input.on_action(step, input.edges.triggered, function()
      if not self.flown then
        self.count = if index == self.count + 1 then index elseif index == 1 then 1 else 0
        self.waited = 0.0
      end
    end)
  end
  input.on_action(params.action, input.edges.triggered, function() self.flown = 0.0 end)
end

function Tower:on_gameplay(dt)
  self.waited += dt
  if self.flown then
    self.flown += dt
    if self.flown > FLIGHT then
      self.flown, self.count = nil, 0
    end
  elseif self.waited > PATIENCE then
    self.count = 0
  end
  local time = self.flown or 0.0
  for index, block in self.blocks do
    local side = index - 2
    block.visible = self.flown ~= nil or index <= self.count
    block.local_position = self.places[index] + vector.create(1.1 * side * time, 0.0,
      math.max(0.0, (4.2 + index) * time - 0.5 * GRAVITY * time * time))
    block.local_rotation = oxygen.math.quat_from_euler_xyz(3.0 * time, 5.0 * side * time, 4.0 * time)
  end
end

return Tower
