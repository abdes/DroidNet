# Banner

Tells the user something they should know now, and offers the best next step. It
has the look of the WinUI 3 `InfoBar`: its colours in every theme, its icons and
its measures.

## Use

```xml
<controls:Banner
    Title="File changed on disk"
    Message="{x:Bind ViewModel.Notice, Mode=OneWay}"
    ActionCommand="{x:Bind ViewModel.ReloadCommand}"
    ActionLabel="Reload"
    Severity="Warning"
    Visibility="{x:Bind ViewModel.IsChangedOnDisk, Mode=OneWay}">
    <controls:Banner.More>
        <MenuFlyout>
            <MenuFlyoutItem Command="{x:Bind ViewModel.KeepMineCommand}" Text="Keep mine" />
        </MenuFlyout>
    </controls:Banner.More>
</controls:Banner>
```

| Property        | What it is                                                          |
| --------------- | ------------------------------------------------------------------- |
| `Title`         | What has happened, in a few words                                   |
| `Message`       | One sentence about it; it wraps, and is never cut off               |
| `Severity`      | The icon and the colour: information, success, warning or error     |
| `ActionLabel`   | The text of the button; without it there is no button               |
| `ActionCommand` | What the button does                                                |
| `More`          | A menu of what else can be done; without it there are no three dots |

## Rules

- **One button at most.** It is the recommended next action, and its text says
  what it does: "Start engine", and not "Retry".
- **Everything else is in the menu.** A banner with nothing more to offer has no
  menu.
- **Something to see and forget is no banner.** When there is nothing to do
  about it, it is a notification.
- **It shows while it is true.** It cannot be closed: bind its `Visibility` to
  what it tells. A screen reader announces it when it appears.
- **Colour is for what it means.** An error is something that has failed. What
  the user has asked for is information.

The button comes right after the message, on the same line. When they do not fit
on one line, the message stands under the title and the button under the
message. The three dots are always at the end.

A banner stands out from the page, whatever its severity: it has a surface of
its own under the colour, an edge in the colour of its severity, and it slides
in when it appears. It does not move when Windows is set to show no animations.

## Restyle

`DefaultBannerStyle` is the default style. The colours are the resources named
`Banner…` in `Banner.xaml`, for the light, the dark and the high contrast theme.

The page _Banner_ of the demo app shows every form.
