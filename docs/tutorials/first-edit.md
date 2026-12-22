# Let the model change code

In this tutorial the model edits a file, builds it and runs it, and you
check and undo what it did. It continues from
[Your first session](first-session.md): you need CodeOSX with a saved
key and the `~/hello` folder.

CodeOSX runs every tool call without asking. Before you let it change
anything, make sure you can see and undo the changes. Here that means
git.

## 1. Put the folder under git

```
$ cd ~/hello
$ git init -q && git add . && git commit -qm "hello"
```

Now `git diff` shows anything the model changes, and `git checkout`
puts it back.

## 2. Ask for a change

```
$ codeosx
```

```
> Make hello.c print "hello, world", then build and run it.
```

The model works in steps, and CodeOSX shows each tool call when it is done:

```
* I'll look at the file first.

• Read hello.c  7 lines

• Edit hello.c  +1 -1
  | 2
  | 3   int main(void)
  | 4   {
  | 5 -     printf("hello\n");
  | 5 +     printf("hello, world\n");
  | 6       return 0;
  | 7   }

• Bash cc -o hello hello.c && ./hello
  | hello, world

* Done. hello.c now prints hello, world; I built it with cc and ran it.
```

The steps may differ; the model may use `make` instead of `cc`. Read
them from the top:

- **Read hello.c, 7 lines.** The model reads a file before it changes
  it. CodeOSX refuses an edit to a file the model has not read, or that
  changed on disk since.
- **Edit hello.c, +1 -1.** One line removed, one added. The lines under
  it are the change, with line numbers: `-` before, `+` after, and the
  lines around it. (`/show` prints the last call again in full, if its
  output was long.)
- **Run.** The command, and what it printed. A command that fails
  (non-zero exit status) gets an `x` instead of `•`.

## 3. Check the change

Open a second terminal, or quit CodeOSX with `/quit`, and look:

```
$ git diff
diff --git a/hello.c b/hello.c
index c5ba823..9ae861d 100644
--- a/hello.c
+++ b/hello.c
@@ -2,6 +2,6 @@

 int main(void)
 {
-    printf("hello\n");
+    printf("hello, world\n");
     return 0;
 }
$ ./hello
hello, world
```

The diff is the one CodeOSX showed. The `hello` program is new: the
model built it. (`git status` lists it as untracked.)

## 4. Ask a follow-up

The conversation continues until you quit or type `/clear`, so the
model remembers what it did:

```
> Now make it take the name to greet as an argument, default "world".
```

Watch the tool calls again. If the model goes in a direction you do
not want, press Ctrl-C: it stops, and a command that was running is
killed. Then say what you want instead.

## 5. Undo

To throw the changes away:

```
$ git checkout -- hello.c
$ rm -f hello
```

## What you did

You let the model edit, build and run code, read its tool calls as they
happened, checked the result with git, and undid it. That is the usual
way to work with CodeOSX: in a folder under version control, with your
work committed before you start.

Where to go next:

- [Run CodeOSX from a script](../how-to/run-one-shot.md) with `-p`
- [Choose the model and the effort](../how-to/choose-model-and-effort.md)
- [Running tools without asking](../explanation/security.md): what the
  model can do, and how to run it safely
- [Interactive session](../reference/interactive.md): every command and
  key
