-- Pressed: once for each press, however long the key is held.
local Ball = oxygen.script {
  params = {
    action = oxygen.param.asset { kind = "input_action",
      description = "What moves the machine" },
    ball = oxygen.param.node { description = "What jumps" },
  },
}

local JUMP, GRAVITY = 4.6, 12.0
local input = oxygen.input

function Ball:on_start()
  self.rest, self.height, self.speed = self.params.ball.local_position, 0.0, 0.0
  input.on_action(self.params.action, input.edges.triggered, function()
    if self.height == 0.0 then
      self.speed = JUMP
    end
  end)
end

function Ball:on_gameplay(dt)
  self.height = math.max(0.0, self.height + self.speed * dt)
  self.speed = if self.height > 0.0 then self.speed - GRAVITY * dt else 0.0
  self.params.ball.local_position = self.rest + vector.create(0.0, 0.0, self.height)
end

return Ball
