# Skins

A **skin** replaces the look of the whole interface — colours, borders, radii,
padding and fonts — without touching C++ or rebuilding. A skin is a directory you
write:

```
~/.config/pengy/skins/<name>/
  skin.json   named colours; any subset, anything omitted falls back
  skin.qss    widget stylesheet
  chat.css    transcript stylesheet
```

All three files are optional. A directory with only `skin.json` is a recolour;
with all three it is a different application.

Choose one in **Settings → UI → Skin**, which applies immediately, or use **Open
skins folder** to get there. Three ship with Pengy:

| Skin | What it is |
|---|---|
| **default** | The look Pengy has always had (Catppuccin Mocha) |
| **latte** | The same design in its light counterpart (Catppuccin Latte) |
| **example** | Deliberately ugly — see below |

| default | latte | example |
|---|---|---|
| ![default](skin-screenshots/default.png) | ![latte](skin-screenshots/latte.png) | ![example](skin-screenshots/example.png) |

The **example** skin exists to answer "is this working?". It looks nothing like
the others — orange, chunky borders, big radii — so you can tell a skin being
applied from a skin silently falling back. If Pengy looks normal after you
selected `example`, something is wrong.

## Making one

Copy a shipped skin and edit it. The bundled ones live inside the binary, so
there is nothing to copy from on disk until you make one — but the `default` and
`latte` files are in the source tree at `gui/assets/skins/`, and `example` is the
best starting point because it demonstrates every part of the format.

The quickest start is to write just `skin.json`:

```json
{
  "bg": "#1a1a1a",
  "fg": "#e0e0e0",
  "primary": "#ff6b35"
}
```

That alone changes the base surfaces and the accent. Everything you did not set
keeps its value from the base theme, so a three-line skin is valid and a wrong
one is obvious rather than broken.

### skin.json

Any key from the theme, in any colour format `QColor` accepts: `#rrggbb`,
`#aarrggbb`, `rgba(...)`, or a named colour. Keys beginning with `_` are ignored,
so `_comment` is a safe place for notes.

The keys the app uses, grouped:

| Group | Keys |
|---|---|
| Surfaces | `bg` `panel` `panel_2` `panel_3` `input_bg` `input_fg` `fg` `muted` |
| Lines | `border` `border_soft` `hover` `selection` |
| Accent | `primary` `primary_hover` `primary_fg` `focus` |
| Semantic | `danger` `danger_hover` `success` `success_soft` `warning` `warning_hover` `running` `declined` |
| Chat roles | `user_label` `assistant_label` |
| Tool / reasoning / notice / error | `tool_bg` `tool_arg_bg` `code_bg` `code_fg` `reasoning_bg` `reasoning_border` `reasoning_fg` `notice_bg` `notice_border` `notice_fg` `error_bg` `error_border` `error_fg` |
| Syntax highlighting | `pygments_style` `syntax_keyword` `syntax_string` `syntax_comment` `syntax_number` |

### skin.qss

A Qt stylesheet. Anything Qt's stylesheet language can express is fair game —
radii, borders, padding, fonts, gradients, images.

`{{name}}` is replaced with that colour from `skin.json` (or the base theme),
and `{{padV}}`, `{{padH}}`, `{{font_family}}`, `{{font_size}}` come from the UI
scale. **An unknown token is left visible** rather than replaced with nothing, so
`border:1px solid {{bordr}}` shows the typo instead of silently losing the
border.

Beyond the standard Qt selectors, the app marks widgets with a class you can
target:

```css
QLabel[pengyClass="muted"] { color:{{muted}}; }
QPushButton[pengyClass="primary-button"] { background-color:{{primary}}; }
```

The classes are semantic — `muted`, not `grey-text` — so you are restyling
intent rather than guessing at each call site. `example/skin.qss` styles all of
them, which doubles as the list.

**A skin cannot change layout.** It cannot move the sidebar, reorder tabs or
float the composer. That is not a stylesheet; it would be a different mechanism.

### chat.css

The transcript is HTML inside a text browser, not widgets, so it has its own
stylesheet and the widget one cannot reach it.

**It is appended to the built-in transcript CSS, not substituted.** Later rules
win in CSS, so a skin overrides what it names and inherits the rest —
attachment galleries, tables and code blocks keep working without you
reimplementing them. That is why a skin can restyle the transcript with a dozen
lines rather than reproducing the whole sheet.

Same `{{token}}` substitution and the same colour vocabulary.

Qt's rich-text CSS is a subset of the real thing, and two limits catch people:
**borders are drawn for text tables and table cells only** (not block elements —
which is why the turn separator is an `<hr>`), and **there are no descendant
selectors** (`.role-header td` never matches; use flat classes).

## How it works

- The skin name lives in `settings.json` as `skin`. An unknown or missing name
  falls back to `default`, so deleting a skin you were using degrades to the
  shipped look rather than to an unstyled window.
- A skin on disk with the same name as a shipped one **wins**, so shipping a skin
  never takes the name away from someone who already has it.
- Everything is chosen at load time from the directory; there is no build step
  and no restart.
- `pengy_skins_test` and `pengy_skin_live_switch_test` cover the format and the
  wiring. `pengy_skin_shot` (`gui/tools/skin_shot.cpp`, built with
  `-DPENGY_BUILD_TESTS=ON`) renders the real window under a named skin and is how
  the screenshots above were produced.
