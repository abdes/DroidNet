-- Watching the game again. Whoever starts the game says that it is recorded, and nothing here
-- has to ask for it. This script stands beside the game: the game does not know of it,
-- and it goes on when the entrance of the giant stops all others.
--
--   oxygen.replay:watch()        the same game again, from its beginning
--   oxygen.replay:take_over()    the player goes on from here
--
-- It looks at the keys in `on_gameplay`. There they are always those of whoever sits here,
-- while the rules get those of the game that is watched.

local Watcher = oxygen.script {
  params = {
    again = oxygen.param.asset { kind = "input_action",
      description = "Plays the same game again, to be watched: R" },
    toggle_build = oxygen.param.asset { kind = "input_action",
      description = "Takes over, and a new tower in the hand: B" },
    take_spark = oxygen.param.asset { kind = "input_action",
      description = "Takes over, and a tower of sparks in the hand: 1" },
    take_cannon = oxygen.param.asset { kind = "input_action",
      description = "Takes over, and a cannon in the hand: 2" },
    take_frost = oxygen.param.asset { kind = "input_action",
      description = "Takes over, and a tower of frost in the hand: 3" },
  },
}

-- Who takes a tower in the hand wants to play. A click alone means nothing: it may only
-- bring the window to the front.
function Watcher:wants_to_play()
  local params = self.params
  return params.toggle_build.was_triggered or params.take_spark.was_triggered
    or params.take_cannon.was_triggered or params.take_frost.was_triggered
end

function Watcher:on_gameplay()
  if self.params.again.was_triggered then
    oxygen.replay:watch()
  elseif self:wants_to_play() and oxygen.replay.is_watching then
    -- The rules hear of the same key in their next tick, so the tower is in the hand.
    oxygen.replay:take_over()
    oxygen.log.info("[tower-defence] the player goes on from here")
  end
end

return Watcher
