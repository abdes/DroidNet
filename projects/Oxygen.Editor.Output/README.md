# Oxygen.Editor.Output

The Output panel: a log view over the editor's output buffer, which the
application fills with the editor's log and its operation results.

`OutputModule` contributes the panel (`log`) to each workspace window and
registers its view model and view there. From the window's start it adds the
player's output (`IPlayerLog`, implemented by LivePreview's play session) to the
buffer, as entries of the `Player` source, whether or not the panel shows; an
entry marks the start of a new play session.

It also adds each line typed for an engine (`IEngineLineLog`, implemented by
LivePreview), and then what the engine has said, in the engine's own words:
among the engine's entries, or the player's when the line went to the game. The
panel comes forward with the line.

The panel presents the log only; producing it belongs to the editor's logging
and to LivePreview.
