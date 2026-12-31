# pyright: strict
"""Read one line in the terminal, with a list of what fits above it.

Nothing here takes over the screen. Only the last lines are redrawn, and they are
erased when the line is entered, so the terminal keeps its history to itself.
"""

from __future__ import annotations

from collections.abc import Callable, Iterable, Sequence
from dataclasses import dataclass
from typing import cast

from prompt_toolkit.application import Application, get_app
from prompt_toolkit.buffer import Buffer
from prompt_toolkit.document import Document
from prompt_toolkit.filters import Always, Condition, Filter
from prompt_toolkit.formatted_text import FormattedText, StyleAndTextTuples
from prompt_toolkit.history import History
from prompt_toolkit.input import Input
from prompt_toolkit.key_binding import KeyBindings, KeyPressEvent
from prompt_toolkit.keys import Keys
from prompt_toolkit.layout import (
    BufferControl,
    ConditionalContainer,
    Dimension,
    FormattedTextControl,
    HSplit,
    Layout,
    Window,
)
from prompt_toolkit.lexers import Lexer
from prompt_toolkit.output import Output
from prompt_toolkit.shortcuts import print_formatted_text
from prompt_toolkit.styles import Style

from .commands import Choice, Language, rank, split

LIST_LINES = 16
LINES_FOR_RESULTS = 6
"""What the list leaves of a small window, your line included."""
SMALLEST_NOTE = 12
SHELL_SIGN = "!"
"""A line that starts with it goes to the shell as it is."""
ALWAYS = Always()
STYLE = Style.from_dict(
    {
        "sign": "ansicyan bold",
        "marked": "bold",
        "letter": "ansiyellow bold",
        "note": "ansibrightblack",
        "status": "ansibrightblack",
        "branch": "ansicyan",
        "changes": "ansiyellow",
        "error": "ansired",
        "completing": "underline",
    }
)


@dataclass(frozen=True)
class Line:
    """One line of a list, with the places of the letters that matched."""

    choice: Choice
    letters: tuple[int, ...] = ()


class ChoiceList:
    """The lines above the prompt. The best one is at the bottom."""

    def __init__(self) -> None:
        self.lines: list[Line] = []
        self.marked: int | None = None
        self._first = 0

    def show(self, lines: list[Line], marked: int | None) -> None:
        self.lines = lines
        self.marked = marked if lines else None
        self._first = 0

    def move(self, steps: int) -> None:
        if not self.lines:
            return
        place = -1 if self.marked is None else self.marked
        self.marked = min(max(place + steps, 0), len(self.lines) - 1)
        self._first = min(self._first, self.marked)
        self._first = max(self._first, self.marked - self.most_lines() + 1)

    @staticmethod
    def most_lines() -> int:
        rows = get_app().output.get_size().rows
        return max(min(LIST_LINES, rows - LINES_FOR_RESULTS), 1)

    def height(self) -> int:
        return min(len(self.lines), self.most_lines())

    def fragments(self) -> StyleAndTextTuples:
        shown = self.lines[self._first : self._first + self.most_lines()]
        names = max((len(line.choice.text) for line in shown), default=0)
        room = get_app().output.get_size().columns - names - 7
        result: StyleAndTextTuples = []
        for place in reversed(range(len(shown))):
            line = shown[place]
            index = self._first + place
            marked = index == self.marked
            base = "class:marked" if marked else ""
            result.append(("class:sign", "▸ " if marked else "  "))
            for column, letter in enumerate(line.choice.text):
                style = f"{base} class:letter" if column in line.letters else base
                result.append((style, letter))
            note = line.choice.note if room >= SMALLEST_NOTE else ""
            if len(note) > room:
                note = note[: room - 1] + "…"
            gap = " " * (names - len(line.choice.text) + 4)
            result.append(("class:note", f"{gap}{note}"))
            if place:
                result.append(("", "\n"))
        return result

    def window(self) -> Window:
        return Window(
            FormattedTextControl(self.fragments),
            height=lambda: Dimension.exact(self.height()),
            dont_extend_height=True,
        )


def _filler() -> Window:
    """The free lines above the list, which keep the prompt at the bottom."""
    return Window(height=Dimension(min=0, preferred=0))


def _on(
    keys: KeyBindings, key: Keys | str, act: Callable[[], object], when: Filter = ALWAYS
) -> None:
    """Do something at a key, whatever the event says."""

    def handle(event: KeyPressEvent) -> None:
        act()

    keys.add(key, filter=when, eager=key == "escape")(handle)


class _Colours(Lexer):
    def __init__(self, prompt: Prompt) -> None:
        self._prompt = prompt

    def lex_document(self, document: Document) -> Callable[[int], StyleAndTextTuples]:
        fragments = self._prompt.colour(document.text)
        return lambda number: fragments if number == 0 else []


class Prompt:
    """The line you type, the list above it and the line under it."""

    def __init__(
        self,
        language: Language,
        history: History,
        status: Callable[[], StyleAndTextTuples],
        place: Callable[[], str] = str,
        *,
        input: Input | None = None,
        output: Output | None = None,
    ) -> None:
        self._language = language
        self._history = history
        self._place = place
        self._list = ChoiceList()
        self._open = False
        self._searching = False
        self._recalling = False
        self._buffer = Buffer(
            history=history,
            multiline=False,
            on_text_changed=lambda _: self._text_changed(),
            on_cursor_position_changed=lambda _: self._refresh(),
        )
        self._app: Application[str] = Application(
            Layout(
                HSplit(
                    [
                        _filler(),
                        ConditionalContainer(
                            self._list.window(), Condition(self._is_open)
                        ),
                        Window(
                            BufferControl(self._buffer, lexer=_Colours(self)),
                            wrap_lines=True,
                            dont_extend_height=True,
                            get_line_prefix=self._sign,
                        ),
                        Window(
                            FormattedTextControl(status),
                            height=1,
                        ),
                    ]
                )
            ),
            key_bindings=self._keys(),
            style=STYLE,
            erase_when_done=True,
            input=input,
            output=output,
        )
        self._app.ttimeoutlen = 0.05  # Esc alone acts at once.

    def read(self) -> str:
        """Return the entered line, with full names, and leave it in the terminal."""
        self._searching = False
        self._close()
        self._recalling = True
        self._buffer.reset()
        self._recalling = False
        sign = f"{self._place()}> "
        line = self._app.run()
        print_formatted_text(
            FormattedText([("class:sign", sign), ("", line)]),
            style=STYLE,
            output=self._app.output,
        )
        return line

    def colour(self, text: str) -> StyleAndTextTuples:
        """Colour what does not fit, and underline the word that the list completes."""
        if self._searching:
            return [("class:completing", text)]
        if self._is_for_shell():
            return [("class:sign", SHELL_SIGN), ("", text[len(SHELL_SIGN) :])]
        start, end = self._word()
        result: StyleAndTextTuples = []
        done = 0
        for word, name in self._language.resolve(text):
            style = "class:error" if name is None else ""
            if self._is_open() and (word.start, word.end) == (start, end):
                style += " class:completing"
            result.append(("", text[done : word.start]))
            result.append((style, text[word.start : word.end]))
            done = word.end
        result.append(("", text[done:]))
        return result

    def _sign(self, number: int, wrapped: int) -> StyleAndTextTuples:
        if number or wrapped:
            return [("", "  ")]
        return [("class:sign", "? " if self._searching else f"{self._place()}> ")]

    def _is_open(self) -> bool:
        return self._open and bool(self._list.lines)

    def _is_for_shell(self) -> bool:
        return self._buffer.text.startswith(SHELL_SIGN)

    def _close(self) -> None:
        self._open = False

    def _word(self) -> tuple[int, int]:
        """Return where the word at the cursor starts and ends."""
        if self._searching:
            return 0, len(self._buffer.text)
        cursor = self._buffer.cursor_position
        for word in split(self._buffer.text):
            if word.start <= cursor <= word.end:
                return word.start, word.end
        return cursor, cursor

    def _text_changed(self) -> None:
        self._open = not self._recalling and (
            self._searching
            or (bool(self._buffer.text.strip()) and not self._is_for_shell())
        )
        self._refresh()

    def _refresh(self) -> None:
        if not self._open:
            return
        text = self._buffer.text
        start, end = self._word()
        query = text[start:end].replace('"', "")
        if self._searching:
            lines = dict.fromkeys(reversed(self._history.get_strings()))
            choices: list[Choice] | None = [Choice(line, "") for line in lines]
        else:
            before = [
                name or word.text for word, name in self._language.resolve(text[:start])
            ]
            choices = self._language.choices(before, query)
        ranked = rank(query, choices or [])
        self._list.show(
            [
                Line(choice, tuple(choice.offset + at for at in found.positions))
                for choice, found in ranked
            ],
            0 if query or self._searching else None,
        )

    def _take(self, *, go_on: bool = True) -> None:
        """Put the marked name in the line."""
        if self._list.marked is None:
            return
        choice = self._list.lines[self._list.marked].choice
        name = choice.text if self._searching else choice.typed
        text = self._buffer.text
        start, end = self._word()
        rest = text[end:]
        space = choice.after if go_on and not self._searching else ""
        if space == " " and rest.startswith(" "):
            rest = rest[1:]
        searching, self._searching = self._searching, False
        self._recalling = searching
        self._buffer.document = Document(
            text[:start] + name + space + rest, start + len(name) + len(space)
        )
        self._recalling = False

    def _recall(self, move: Callable[[], None]) -> None:
        self._recalling = True
        move()
        self._recalling = False
        self._close()

    def _enter(self) -> None:
        if self._is_open():
            self._take(go_on=False)
        text = self._buffer.text
        if self._is_for_shell():
            self._close()
            self._buffer.append_to_history()
            self._app.exit(result=text)
            return
        names = [name for _, name in self._language.resolve(text)]
        self._close()
        if not names or None in names:
            return
        line = " ".join(cast(Sequence[str], names))
        self._recalling = True
        self._buffer.text = line
        self._recalling = False
        self._buffer.append_to_history()
        self._app.exit(result=line)

    def _keys(self) -> KeyBindings:
        keys = KeyBindings()
        is_open = Condition(self._is_open)
        marked = Condition(lambda: self._is_open() and self._list.marked is not None)
        in_word = Condition(lambda: self._word()[0] != self._word()[1])
        searching = Condition(lambda: self._searching)
        in_quotes = Condition(
            lambda: self._buffer.document.text_before_cursor.count('"') % 2 == 1
        )

        @keys.add("up", filter=is_open)
        def _(event: KeyPressEvent) -> None:
            self._list.move(1)

        @keys.add("down", filter=is_open)
        def _(event: KeyPressEvent) -> None:
            self._list.move(-1)

        @keys.add("pageup", filter=is_open)
        def _(event: KeyPressEvent) -> None:
            self._list.move(self._list.most_lines())

        @keys.add("pagedown", filter=is_open)
        def _(event: KeyPressEvent) -> None:
            self._list.move(-self._list.most_lines())

        @keys.add("up", filter=~is_open)
        def _(event: KeyPressEvent) -> None:
            self._recall(self._buffer.history_backward)

        @keys.add("down", filter=~is_open)
        def _(event: KeyPressEvent) -> None:
            self._recall(self._buffer.history_forward)

        @keys.add("tab")
        def _(event: KeyPressEvent) -> None:
            if self._is_for_shell() and not self._searching:
                return
            if not self._is_open():
                self._open = True
                self._refresh()
            elif self._list.marked is None:
                self._list.move(1)
            else:
                self._take()

        @keys.add("space", filter=marked & in_word & ~searching & ~in_quotes)
        def _(event: KeyPressEvent) -> None:
            self._take()

        @keys.add("enter")
        def _(event: KeyPressEvent) -> None:
            self._enter()

        @keys.add("escape", eager=True, filter=is_open | searching)
        def _(event: KeyPressEvent) -> None:
            self._searching = False
            self._close()

        @keys.add("c-r")
        def _(event: KeyPressEvent) -> None:
            self._searching = True
            self._open = True
            self._refresh()

        @keys.add("c-c")
        def _(event: KeyPressEvent) -> None:
            self._searching = False
            self._buffer.reset()
            self._close()

        @keys.add("c-d", filter=Condition(lambda: not self._buffer.text))
        def _(event: KeyPressEvent) -> None:
            event.app.exit(exception=EOFError)

        @keys.add(Keys.BracketedPaste)
        def _(event: KeyPressEvent) -> None:
            self._buffer.insert_text(" ".join(event.data.split()))

        return keys


def ask(
    question: str,
    answers: Iterable[tuple[str, str]],
    *,
    input: Input | None = None,
    output: Output | None = None,
) -> str | None:
    """Let the person choose by arrows or letter; Esc returns None.

    Each answer is a letter and what it means. The first one is marked.
    """
    choices = [Choice(letter, meaning) for letter, meaning in answers]
    keys = KeyBindings()

    def leave() -> None:
        app.exit(
            result=None if box.marked is None else box.lines[box.marked].choice.text
        )

    box = ChoiceList()
    box.show([Line(choice) for choice in choices], 0)

    def cancel() -> None:
        app.exit(result=None)

    _on(keys, "up", lambda: box.move(1))
    _on(keys, "down", lambda: box.move(-1))
    _on(keys, "enter", leave)
    _on(keys, "escape", cancel)
    _on(keys, "c-c", cancel)
    for place, choice in enumerate(choices):

        def pick(place: int = place) -> None:
            box.marked = place
            leave()

        _on(keys, choice.text, pick)

    app: Application[str | None] = Application(
        Layout(
            HSplit(
                [
                    _filler(),
                    box.window(),
                    Window(FormattedTextControl(question), height=1),
                ]
            )
        ),
        key_bindings=keys,
        style=STYLE,
        erase_when_done=True,
        input=input,
        output=output,
    )
    app.ttimeoutlen = 0.05
    answer = app.run()
    meaning = {choice.text: choice.note for choice in choices}
    said = "Cancelled" if answer is None else meaning[answer]
    print_formatted_text(f"{question} {said}", output=app.output)
    return answer
