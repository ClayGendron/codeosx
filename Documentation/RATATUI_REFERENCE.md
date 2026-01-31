# Ratatui Architecture Reference for CodeOSX

This document captures key patterns and code examples from ratatui for implementing the CodeOSX CLI component library in GNU C89.

---

## 1. Buffer & Cell System

### Buffer Structure
**File:** `ratatui-core/src/buffer/buffer.rs`

```rust
pub struct Buffer {
    pub area: Rect,
    pub content: Vec<Cell>,  // Flat array: index = (y - area.y) * width + (x - area.x)
}
```

**C89 Translation:**
```c
typedef struct {
    ui_rect_t area;
    ui_cell_t *cells;      /* Flat array, size = width * height */
    ui_cell_t *previous;   /* Previous frame for diff */
    size_t capacity;
} ui_buffer_t;

/* Indexing formula */
size_t index = (y - area.y) * area.width + (x - area.x);
```

### Cell Structure
**File:** `ratatui-core/src/buffer/cell.rs`

```rust
pub struct Cell {
    symbol: Option<CompactString>,  // Unicode grapheme (None = space)
    pub fg: Color,
    pub bg: Color,
    pub modifier: Modifier,
    pub skip: bool,  // Skip during diff
}
```

**C89 Translation:**
```c
typedef struct {
    char ch;           /* ASCII char (or first UTF-8 byte) */
    int bold;          /* 0 or 1 */
    int dim;
    int underline;
    int reverse;
    int fg_color;      /* -1 = default, 0-255 for indexed */
    int bg_color;
} ui_cell_t;
```

### set_string Method
Handles UTF-8 graphemes, filters control characters, resets cells for wide characters:

```rust
pub fn set_stringn(&mut self, mut x: u16, y: u16, string: T, max_width: usize, style: S) {
    let graphemes = UnicodeSegmentation::graphemes(string.as_ref(), true)
        .filter(|symbol| !symbol.contains(char::is_control))
        .map(|symbol| (symbol, symbol.width() as u16))
        .filter(|(_symbol, width)| *width > 0);

    for (symbol, width) in graphemes {
        self[(x, y)].set_symbol(symbol).set_style(style);
        x += 1;
        // Reset following cells for multi-width chars
        while x < next_symbol {
            self[(x, y)].reset();
            x += 1;
        }
    }
}
```

### Diff Algorithm
Compares current vs previous buffer, returns only changed cells:

```rust
pub fn diff(&self, other: &Self) -> Vec<(u16, u16, &Cell)> {
    let mut updates = vec![];
    for (i, (current, previous)) in next_buffer.iter().zip(previous_buffer).enumerate() {
        if current != previous {
            let (x, y) = self.pos_of(i);
            updates.push((x, y, &next_buffer[i]));
        }
    }
    updates
}
```

---

## 2. Style System

### Modifier Bitflags
**File:** `ratatui-core/src/style.rs`

```rust
pub struct Modifier: u16 {
    const BOLD              = 0b0000_0000_0001;
    const DIM               = 0b0000_0000_0010;
    const ITALIC            = 0b0000_0000_0100;
    const UNDERLINED        = 0b0000_0000_1000;
    const SLOW_BLINK        = 0b0000_0001_0000;
    const RAPID_BLINK       = 0b0000_0010_0000;
    const REVERSED          = 0b0000_0100_0000;
    const HIDDEN            = 0b0000_1000_0000;
    const CROSSED_OUT       = 0b0001_0000_0000;
}
```

**C89 Translation:**
```c
#define UI_MOD_NONE      0
#define UI_MOD_BOLD      (1 << 0)
#define UI_MOD_DIM       (1 << 1)
#define UI_MOD_ITALIC    (1 << 2)
#define UI_MOD_UNDERLINE (1 << 3)
#define UI_MOD_REVERSE   (1 << 6)
```

### Style Struct
Uses `Option<Color>` so `None` means "don't change":

```rust
pub struct Style {
    pub fg: Option<Color>,
    pub bg: Option<Color>,
    pub add_modifier: Modifier,  // Bits to turn ON
    pub sub_modifier: Modifier,  // Bits to turn OFF
}
```

### Style Patching (Composition)
```rust
pub fn patch(mut self, other: Self) -> Self {
    self.fg = other.fg.or(self.fg);  // Use other's if set, else keep self's
    self.bg = other.bg.or(self.bg);
    self.add_modifier.remove(other.sub_modifier);
    self.add_modifier.insert(other.add_modifier);
    self.sub_modifier.remove(other.add_modifier);
    self.sub_modifier.insert(other.sub_modifier);
    self
}
```

**C89 Translation:**
```c
ui_style_t ui_style_patch(ui_style_t base, ui_style_t overlay) {
    ui_style_t result = base;
    if (overlay.fg >= 0) result.fg = overlay.fg;
    if (overlay.bg >= 0) result.bg = overlay.bg;
    result.modifiers |= overlay.modifiers;  /* Add modifiers */
    return result;
}
```

### Color Enum
```rust
pub enum Color {
    Reset,      // Default terminal color
    Black, Red, Green, Yellow, Blue, Magenta, Cyan, Gray,
    DarkGray, LightRed, LightGreen, LightYellow, LightBlue, LightMagenta, LightCyan, White,
    Rgb(u8, u8, u8),   // True color
    Indexed(u8),        // 256-color palette
}
```

**C89 Translation:**
```c
#define UI_COLOR_DEFAULT -1
#define UI_COLOR_BLACK   0
#define UI_COLOR_RED     1
#define UI_COLOR_GREEN   2
#define UI_COLOR_YELLOW  3
#define UI_COLOR_BLUE    4
#define UI_COLOR_MAGENTA 5
#define UI_COLOR_CYAN    6
#define UI_COLOR_WHITE   7
/* 8-15: bright variants */
/* 16-255: 256-color palette */
```

---

## 3. Widget Pattern

### Widget Trait (Stateless)
```rust
pub trait Widget {
    fn render(self, area: Rect, buf: &mut Buffer);
}
```

### StatefulWidget Trait (External State)
```rust
pub trait StatefulWidget {
    type State;
    fn render(self, area: Rect, buf: &mut Buffer, state: &mut Self::State);
}
```

**C89 Translation:**
```c
/* Stateless widget render function */
typedef void (*ui_render_fn)(void *widget, ui_rect_t area, ui_buffer_t *buf);

/* Stateful widget render function */
typedef void (*ui_render_stateful_fn)(void *widget, ui_rect_t area,
                                       ui_buffer_t *buf, void *state);
```

---

## 4. Rect and Layout

### Rect Structure
**File:** `ratatui-core/src/layout/rect.rs`

```rust
pub struct Rect {
    pub x: u16,
    pub y: u16,
    pub width: u16,
    pub height: u16,
}
```

### Key Rect Methods

```rust
// Edge accessors
pub const fn left(self) -> u16 { self.x }
pub const fn right(self) -> u16 { self.x.saturating_add(self.width) }
pub const fn top(self) -> u16 { self.y }
pub const fn bottom(self) -> u16 { self.y.saturating_add(self.height) }

// Shrink by margin
pub const fn inner(self, margin: Margin) -> Self {
    Self {
        x: self.x.saturating_add(margin.horizontal),
        y: self.y.saturating_add(margin.vertical),
        width: self.width.saturating_sub(margin.horizontal * 2),
        height: self.height.saturating_sub(margin.vertical * 2),
    }
}

// Check if position is inside
pub const fn contains(self, position: Position) -> bool {
    position.x >= self.x && position.x < self.right()
        && position.y >= self.y && position.y < self.bottom()
}

// Intersection of two rects
pub fn intersection(self, other: Self) -> Self {
    let x1 = max(self.x, other.x);
    let y1 = max(self.y, other.y);
    let x2 = min(self.right(), other.right());
    let y2 = min(self.bottom(), other.bottom());
    Self { x: x1, y: y1, width: x2 - x1, height: y2 - y1 }
}
```

**C89 Translation:**
```c
typedef struct {
    int x, y;
    int width, height;
} ui_rect_t;

int ui_rect_right(ui_rect_t r) { return r.x + r.width; }
int ui_rect_bottom(ui_rect_t r) { return r.y + r.height; }

ui_rect_t ui_rect_inner(ui_rect_t r, int margin) {
    ui_rect_t inner;
    inner.x = r.x + margin;
    inner.y = r.y + margin;
    inner.width = r.width > margin * 2 ? r.width - margin * 2 : 0;
    inner.height = r.height > margin * 2 ? r.height - margin * 2 : 0;
    return inner;
}

int ui_rect_contains(ui_rect_t r, int x, int y) {
    return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}
```

### Constraint Types
```rust
pub enum Constraint {
    Min(u16),        // At least this size (priority 1)
    Max(u16),        // At most this size (priority 2)
    Length(u16),     // Exact size (priority 3)
    Percentage(u16), // % of available (priority 4)
    Ratio(u32, u32), // Ratio num/denom (priority 5)
    Fill(u16),       // Fill remaining with weight (priority 6)
}
```

**C89 Translation:**
```c
typedef enum {
    UI_CONSTRAINT_FIXED,
    UI_CONSTRAINT_PERCENT,
    UI_CONSTRAINT_MIN,
    UI_CONSTRAINT_FILL
} ui_constraint_type_t;

typedef struct {
    ui_constraint_type_t type;
    int value;
} ui_constraint_t;

#define UI_FIXED(n)   ((ui_constraint_t){UI_CONSTRAINT_FIXED, (n)})
#define UI_PERCENT(n) ((ui_constraint_t){UI_CONSTRAINT_PERCENT, (n)})
#define UI_FILL(n)    ((ui_constraint_t){UI_CONSTRAINT_FILL, (n)})
```

---

## 5. Border System

### Borders Bitflags
```rust
pub struct Borders: u8 {
    const TOP    = 0b0001;
    const RIGHT  = 0b0010;
    const BOTTOM = 0b0100;
    const LEFT   = 0b1000;
    const ALL    = 0b1111;
}
```

**C89 Translation:**
```c
#define UI_BORDER_NONE   0
#define UI_BORDER_TOP    (1 << 0)
#define UI_BORDER_RIGHT  (1 << 1)
#define UI_BORDER_BOTTOM (1 << 2)
#define UI_BORDER_LEFT   (1 << 3)
#define UI_BORDER_ALL    0x0F
```

### BorderSet Structure
```rust
pub struct Set {
    pub top_left: &str,
    pub top_right: &str,
    pub bottom_left: &str,
    pub bottom_right: &str,
    pub vertical_left: &str,
    pub vertical_right: &str,
    pub horizontal_top: &str,
    pub horizontal_bottom: &str,
}
```

### Border Character Constants

| Type | TL | TR | BL | BR | H | V |
|------|----|----|----|----|---|---|
| **ASCII** | `+` | `+` | `+` | `+` | `-` | `|` |
| **Plain** | `┌` | `┐` | `└` | `┘` | `─` | `│` |
| **Rounded** | `╭` | `╮` | `╰` | `╯` | `─` | `│` |
| **Double** | `╔` | `╗` | `╚` | `╝` | `═` | `║` |
| **Thick** | `┏` | `┓` | `┗` | `┛` | `━` | `┃` |

**C89 Translation:**
```c
typedef struct {
    const char *top_left;
    const char *top_right;
    const char *bottom_left;
    const char *bottom_right;
    const char *horizontal;
    const char *vertical;
} ui_border_set_t;

static const ui_border_set_t UI_BORDER_ASCII = {
    "+", "+", "+", "+", "-", "|"
};

static const ui_border_set_t UI_BORDER_PLAIN = {
    "\xe2\x94\x8c", "\xe2\x94\x90",  /* ┌ ┐ */
    "\xe2\x94\x94", "\xe2\x94\x98",  /* └ ┘ */
    "\xe2\x94\x80", "\xe2\x94\x82"   /* ─ │ */
};

static const ui_border_set_t UI_BORDER_ROUNDED = {
    "\xe2\x95\xad", "\xe2\x95\xae",  /* ╭ ╮ */
    "\xe2\x95\xb0", "\xe2\x95\xaf",  /* ╰ ╯ */
    "\xe2\x94\x80", "\xe2\x94\x82"   /* ─ │ */
};

static const ui_border_set_t UI_BORDER_DOUBLE = {
    "\xe2\x95\x94", "\xe2\x95\x97",  /* ╔ ╗ */
    "\xe2\x95\x9a", "\xe2\x95\x9d",  /* ╚ ╝ */
    "\xe2\x95\x90", "\xe2\x95\x91"   /* ═ ║ */
};
```

---

## 6. Block Widget

### Block Structure
```rust
pub struct Block {
    titles: Vec<(Option<TitlePosition>, Line)>,
    borders: Borders,
    border_style: Style,
    border_set: border::Set,
    style: Style,
    padding: Padding,
}
```

### inner() Method
Calculates usable area after borders and padding:

```rust
pub fn inner(&self, area: Rect) -> Rect {
    let mut inner = area;

    if self.borders.intersects(Borders::LEFT) {
        inner.x = inner.x.saturating_add(1);
        inner.width = inner.width.saturating_sub(1);
    }
    if self.borders.intersects(Borders::TOP) {
        inner.y = inner.y.saturating_add(1);
        inner.height = inner.height.saturating_sub(1);
    }
    if self.borders.intersects(Borders::RIGHT) {
        inner.width = inner.width.saturating_sub(1);
    }
    if self.borders.intersects(Borders::BOTTOM) {
        inner.height = inner.height.saturating_sub(1);
    }

    // Apply padding
    inner.x += self.padding.left;
    inner.y += self.padding.top;
    inner.width -= self.padding.left + self.padding.right;
    inner.height -= self.padding.top + self.padding.bottom;

    inner
}
```

### Border Rendering
```rust
fn render_borders(&self, area: Rect, buf: &mut Buffer) {
    let left = area.left();
    let right = area.right() - 1;
    let top = area.top();
    let bottom = area.bottom() - 1;

    // Corners
    if self.borders.contains(Borders::LEFT | Borders::TOP) {
        buf[(left, top)].set_symbol(self.border_set.top_left);
    }
    if self.borders.contains(Borders::RIGHT | Borders::TOP) {
        buf[(right, top)].set_symbol(self.border_set.top_right);
    }
    // ... bottom corners ...

    // Edges
    if self.borders.contains(Borders::TOP) {
        for x in (left + 1)..right {
            buf[(x, top)].set_symbol(self.border_set.horizontal_top);
        }
    }
    // ... other edges ...
}
```

---

## 7. List Widget

### ListState (External State)
```rust
pub struct ListState {
    pub offset: usize,           // First visible item
    pub selected: Option<usize>, // Currently selected item
}
```

### Scroll Calculation
```rust
fn get_items_bounds(&self, selected: Option<usize>, offset: usize, max_height: usize)
    -> (usize, usize)
{
    let mut first_visible = offset;
    let mut last_visible = offset;
    let mut height = 0;

    // Calculate visible items from offset
    for item in self.items.iter().skip(offset) {
        if height + item.height() > max_height {
            break;
        }
        height += item.height();
        last_visible += 1;
    }

    // Scroll to keep selected visible
    if let Some(selected) = selected {
        while selected >= last_visible {
            last_visible += 1;
            first_visible += 1;
        }
        while selected < first_visible {
            first_visible -= 1;
        }
    }

    (first_visible, last_visible)
}
```

### Item Rendering with Highlight
```rust
for (i, item) in self.items.iter().enumerate().skip(state.offset) {
    let row_area = Rect::new(x, y, list_area.width, item.height());

    // Render item content
    Widget::render(&item.content, item_area, buf);

    // Apply highlight to selected
    if state.selected == Some(i) {
        buf.set_style(row_area, self.highlight_style);
        // Render highlight symbol (e.g., "❯ ")
        highlight_symbol.render(Rect::new(x, y, symbol_width, 1), buf);
    }

    y += item.height();
}
```

---

## 8. Gauge Widget

### Progress Bar Rendering
```rust
fn render_gauge(&self, gauge_area: Rect, buf: &mut Buffer) {
    let filled_width = (gauge_area.width as f64 * self.ratio) as u16;

    // Render filled portion
    for y in gauge_area.top()..gauge_area.bottom() {
        for x in gauge_area.left()..(gauge_area.left() + filled_width) {
            buf[(x, y)]
                .set_symbol(symbols::block::FULL)  // "█"
                .set_fg(self.gauge_style.fg)
                .set_bg(self.gauge_style.bg);
        }
    }

    // Unicode fractional blocks for sub-character precision
    if self.use_unicode && self.ratio < 1.0 {
        let frac = (gauge_area.width as f64 * self.ratio) % 1.0;
        buf[(filled_width, y)].set_symbol(get_unicode_block(frac));
    }

    // Render centered label
    let label = format!("{}%", (self.ratio * 100.0) as u8);
    let label_x = gauge_area.left() + (gauge_area.width - label.len()) / 2;
    buf.set_string(label_x, gauge_area.top(), &label, self.label_style);
}

fn get_unicode_block(frac: f64) -> &'static str {
    match (frac * 8.0).round() as u16 {
        1 => "▏", 2 => "▎", 3 => "▍", 4 => "▌",
        5 => "▋", 6 => "▊", 7 => "▉", 8 => "█",
        _ => " ",
    }
}
```

---

## 9. Text Wrapping (Paragraph)

### Word Wrapper State Machine
```rust
pub struct WordWrapper {
    max_line_width: u16,
    current_line: Vec<StyledGrapheme>,
    pending_word: Vec<StyledGrapheme>,
    pending_whitespace: VecDeque<StyledGrapheme>,
    trim: bool,
}
```

### Wrapping Algorithm
```rust
for grapheme in line_symbols {
    let is_whitespace = grapheme.is_whitespace();
    let symbol_width = grapheme.symbol.width();

    // Word boundary detection
    let word_found = non_whitespace_previous && is_whitespace;

    if word_found {
        // Flush whitespace and word to line
        if !self.trim || !pending_line.is_empty() {
            pending_line.extend(self.pending_whitespace.drain(..));
        }
        pending_line.append(&mut self.pending_word);
    }

    // Check for line overflow
    if line_width + word_width >= self.max_line_width {
        self.wrapped_lines.push_back(mem::take(&mut pending_line));
        line_width = 0;
    }

    // Buffer grapheme
    if is_whitespace {
        self.pending_whitespace.push_back(grapheme);
    } else {
        self.pending_word.push(grapheme);
    }
}
```

---

## 10. Key Design Patterns Summary

| Pattern | Ratatui Approach | C89 Translation |
|---------|------------------|-----------------|
| **Buffer indexing** | `content[y * width + x]` | Same formula |
| **Widget dispatch** | Trait objects `dyn Widget` | Function pointers |
| **State ownership** | External `*State` structs | Same pattern |
| **Style composition** | `style.patch(other)` | Struct merge with precedence |
| **Modifiers** | Bitflags with add/sub | `uint16_t` with `|` and `&~` |
| **Option types** | `Option<Color>` for "inherit" | `-1` sentinel value |
| **Overflow handling** | `saturating_add/sub` | Manual bounds checks |
| **Allocation** | `Vec<T>` with `.push()` | `malloc` + `realloc` |
| **String storage** | `CompactString` inline | `char[8]` fixed buffer |

---

## 11. Unicode Block Characters Reference

### Progress Bar Blocks
```
Full:    █  (U+2588)
7/8:     ▉  (U+2589)
3/4:     ▊  (U+258A)
5/8:     ▋  (U+258B)
1/2:     ▌  (U+258C)
3/8:     ▍  (U+258D)
1/4:     ▎  (U+258E)
1/8:     ▏  (U+258F)
```

### Box Drawing Characters
```
Light:   ─ │ ┌ ┐ └ ┘ ├ ┤ ┬ ┴ ┼
Heavy:   ━ ┃ ┏ ┓ ┗ ┛ ┣ ┫ ┳ ┻ ╋
Double:  ═ ║ ╔ ╗ ╚ ╝ ╠ ╣ ╦ ╩ ╬
Rounded: ─ │ ╭ ╮ ╰ ╯
```

### Spinner Characters (common sets)
```
ASCII:   | / - \
Dots:    ⠋ ⠙ ⠹ ⠸ ⠼ ⠴ ⠦ ⠧ ⠇ ⠏
Braille: ⣾ ⣽ ⣻ ⢿ ⡿ ⣟ ⣯ ⣷
```
