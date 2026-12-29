-- Released: the key presses the spring down, and it fires when the key is let go.
local Spring = oxygen.script {
  params = {
    action = oxygen.param.asset { kind = "input_action",
      description = "What moves the machine" },
    spring = oxygen.param.node { description = "What is pressed down" },
    ball = oxygen.param.node { description = "What it throws" },
  },
}

local DEPTH, JUMP, GRAVITY = 0.42, 5.4, 12.0
local input = oxygen.input

function Spring:on_start()
  self.down, self.height, self.speed = 0.0, 0.0, 0.0
  self.spring_rest = self.params.spring.local_position
  self.ball_rest = self.params.ball.local_position
  input.on_action(self.params.action, input.edges.triggered, function()
    self.speed = JUMP
  end)
end

function Spring:on_gameplay(dt)
  local is_held = input.value(self.params.action) == true
  local pace = if is_held then 9.0 else 30.0
  self.down += ((if is_held then DEPTH else 0.0) - self.down) * (1.0 - math.exp(-pace * dt))
  self.height = math.max(0.0, self.height + self.speed * dt)
  self.speed = if self.height > 0.0 then self.speed - GRAVITY * dt else 0.0
  self.params.spring.local_position = self.spring_rest - vector.create(0.0, 0.0, self.down)
  -- The ball lies on the plate, or flies above it.
  local ball = if self.height > 0.0 then self.height else -self.down
  self.params.ball.local_position = self.ball_rest + vector.create(0.0, 0.0, ball)
end

return Spring
