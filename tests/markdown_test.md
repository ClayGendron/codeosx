# Markdown Test Document

This document tests all markdown features supported by CodeOSX.

## Headers

### Level 3 Header
#### Level 4 Header

## Text Formatting

This is **bold text** and this is *italic text*.

You can also combine **bold and *italic* together**.

Here is some `inline code` in a sentence.

## Lists

### Bullet Lists

- First item
- Second item
- Third item
  - Nested item 1
  - Nested item 2
- Fourth item

### Numbered Lists

1. First step
2. Second step
3. Third step
4. Fourth step

## Code Blocks

### Python Code

```python
def fibonacci(n):
    if n <= 1:
        return n
    return fibonacci(n-1) + fibonacci(n-2)

# Calculate first 10 Fibonacci numbers
for i in range(10):
    print(f"F({i}) = {fibonacci(i)}")
```

### C Code

```c
#include <stdio.h>

int main(void) {
    int i;
    printf("Hello from CodeOSX!\n");

    for (i = 0; i < 5; i++) {
        printf("Count: %d\n", i);
    }

    return 0;
}
```

### JavaScript Code

```javascript
function greet(name) {
    return `Hello, ${name}!`;
}

const names = ['Alice', 'Bob', 'Charlie'];
names.forEach(name => console.log(greet(name)));
```

### Bash Code

```bash
#!/bin/bash

echo "Running tests..."
for file in *.c; do
    gcc -o "${file%.c}" "$file"
    echo "Compiled $file"
done
```

## Tables

### Simple Table

| Name    | Age | City          |
|---------|-----|---------------|
| Alice   | 30  | New York      |
| Bob     | 25  | San Francisco |
| Charlie | 35  | Seattle       |

### Table with Formatting

| Feature            | Status | Notes                    |
|--------------------|--------|--------------------------|
| **Bold text**      | Done   | Works in tables          |
| *Italic text*      | Done   | Also works               |
| `Code`             | Done   | Inline code supported    |

### Wide Table

| Column 1 | Column 2 | Column 3 | Column 4 | Column 5 |
|----------|----------|----------|----------|----------|
| A1       | B1       | C1       | D1       | E1       |
| A2       | B2       | C2       | D2       | E2       |
| A3       | B3       | C3       | D3       | E3       |

### Table with Long Content

| Command        | Description                                          | Example                    |
|----------------|------------------------------------------------------|----------------------------|
| read_file      | Reads the contents of a file from the filesystem     | read_file path.txt         |
| write_file     | Writes content to a file, creating or overwriting it | write_file data.txt        |
| list_directory | Lists all files and folders in a directory           | list_directory /home/user  |

## Blockquotes

> This is a blockquote. It can contain multiple sentences.
> It continues on the next line.

> Another blockquote with **bold** and *italic* text.

## Horizontal Rules

---

Text after horizontal rule.

***

Text after another horizontal rule.

## Mixed Content

Here's a complex example with **bold**, *italic*, and `code`:

1. First, install the dependencies with `npm install`
2. Then run the **build script** using:

```bash
npm run build
```

3. Finally, *test* your changes:

| Test Type  | Command           | Status |
|------------|-------------------|--------|
| Unit       | `npm test`        | Pass   |
| Integration| `npm run e2e`     | Pass   |
| Linting    | `npm run lint`    | Pass   |

## Edge Cases

### Empty Table

| A | B | C |
|---|---|---|
|   |   |   |

### Single Column Table

| Items |
|-------|
| One   |
| Two   |
| Three |

### Table with Special Characters

| Symbol | Name       | Unicode |
|--------|------------|---------|
| @      | At         | U+0040  |
| #      | Hash       | U+0023  |
| $      | Dollar     | U+0024  |
| %      | Percent    | U+0025  |

### Nested Formatting

- Item with **bold** and *italic*
- Item with `code` and **bold `code`**
- Item with [links are not supported yet]

### Code Block Without Language

```
Plain text code block
No syntax highlighting
Just monospace font
```

## Summary

This document tests:
- ✓ Headers (H1-H6)
- ✓ Bold and italic
- ✓ Inline code
- ✓ Bullet lists (nested)
- ✓ Numbered lists
- ✓ Code blocks with syntax highlighting
- ✓ Tables (simple and complex)
- ✓ Blockquotes
- ✓ Horizontal rules
- ✓ Mixed formatting
