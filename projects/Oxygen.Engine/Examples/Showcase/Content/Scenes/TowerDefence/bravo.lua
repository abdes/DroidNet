-- A cutscene between two levels: golden letters, and fireworks behind them. It is a scene
-- like all others. When it has been seen, or somebody clicks, it is won too, and the game
-- goes on. What the level before has given goes along.

local Bravo = oxygen.script {
  params = {
    camera = oxygen.param.node { description = "It moves slowly towards the letters" },
    go_on = oxygen.param.asset { kind = "input_action", description = "Does not wait: a click" },
    warm = oxygen.param.asset { kind = "material", description = "Hot sparks" },
    cold = oxygen.param.asset { kind = "material", description = "Cold sparks" },
    gold = oxygen.param.asset { kind = "material", description = "Golden sparks" },
    seconds = oxygen.param.float { default = 9.0, min = 0.0,
      description = "How long it is seen. 0 is for ever: the game ends here" },
  },
}

local scene = oxygen.scene
local vec3 = vector.create

local GRAVITY = vec3(0.0, 0.0, -5.0)
local MOST_SPARKS = 760
local SPARK = 0.34
local COLORS = { vec3(1.0, 0.6, 0.22), vec3(0.4, 0.8, 1.0), vec3(1.0, 0.75, 0.2) }

function Bravo:on_start()
  self.played, self.next_rocket, self.is_over = 0.0, 0.0, false
  self.sparks = {}
  self.materials = { self.params.warm, self.params.cold, self.params.gold }
end

-- The rules: how long it is seen.
function Bravo:on_fixed_scene_mutation(dt)
  self.played += dt
  local has_seen_it = self.params.seconds > 0.0 and self.played >= self.params.seconds
  local has_clicked = self.params.seconds > 0.0 and self.played > 1.0
    and self.params.go_on.was_triggered
  if (has_seen_it or has_clicked) and not self.is_over then
    self.is_over = true
    oxygen.game:won(oxygen.game.brought)
  end
end

local function anywhere()
  local around, up = math.random() * 2.0 * math.pi, math.random() * 2.0 - 1.0
  local out = math.sqrt(1.0 - up * up)
  return vec3(math.cos(around) * out, math.sin(around) * out, up)
end

-- One rocket opens: a ball of sparks, and its light on the letters and the sea.
function Bravo:open_rocket()
  local kind = math.random(#self.materials)
  local place = vec3(-14.0 + 28.0 * math.random(), 7.0 + 9.0 * math.random(),
    8.0 + 6.0 * math.random())
  local power = 8.0 + 5.0 * math.random()
  for _ = 1, 80 do
    if #self.sparks >= MOST_SPARKS then
      break
    end
    local spark = scene:create("Spark", { geometry = "cube", material = self.materials[kind],
      local_position = place, local_scale = vector.one * SPARK })
    if spark then
      spark.casts_shadows = false
      table.insert(self.sparks, { node = spark, place = place,
        speed = anywhere() * (power * (0.75 + 0.25 * math.random())),
        life = 1.5 + 0.9 * math.random(), age = 0.0 })
    end
  end
  local flash = scene:create("Flash", { local_position = place })
  if flash then
    flash:attach_point_light({ color_rgb = COLORS[kind], range = 40.0,
      luminous_flux_lm = 60000.0, casts_shadows = false })
    table.insert(self.sparks, { node = flash, place = place, speed = vector.zero, life = 0.35,
      age = 0.0, is_flash = true })
  end
end

-- The show: it is another one each time, and changes nothing.
function Bravo:on_scene_mutation(dt)
  self.next_rocket -= dt
  if self.next_rocket <= 0.0 then
    self.next_rocket = 0.18 + 0.45 * math.random()
    self:open_rocket()
  end
  for index = #self.sparks, 1, -1 do
    local spark = self.sparks[index]
    spark.age += dt
    if spark.age >= spark.life then
      scene:destroy(spark.node)
      table.remove(self.sparks, index)
    elseif not spark.is_flash then
      spark.speed += GRAVITY * dt - spark.speed * (0.9 * dt)
      spark.place += spark.speed * dt
      spark.node:teleport(spark.place)
      spark.node.local_scale = vector.one * (SPARK * (1.0 - spark.age / spark.life))
    end
  end
  self.params.camera:translate(vec3(0.0, 0.22 * dt, 0.0))
end

return Bravo
