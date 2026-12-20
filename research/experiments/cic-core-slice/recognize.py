import re
import sys
from pathlib import Path

TOKEN = re.compile(r"\s+|//[^\n]*|=>|->|[A-Za-z_][A-Za-z_0-9]*|[(){}:,;=]")
IDENT = re.compile(r"[A-Za-z_][A-Za-z_0-9]*\Z")
KEYWORDS = {
    "as", "decreases", "fn", "in", "inductive", "let", "match", "Prop",
    "return", "test", "theorem", "Type",
}


class Parser:
    def __init__(self, text):
        self.tokens = []
        pos = 0
        while pos < len(text):
            match = TOKEN.match(text, pos)
            if not match:
                raise SyntaxError(f"unexpected character at offset {pos}: {text[pos]!r}")
            token = match.group()
            if not token.isspace() and not token.startswith("//"):
                self.tokens.append((token, pos))
            pos = match.end()
        self.tokens.append(("<eof>", len(text)))
        self.pos = 0

    def peek(self, distance=0):
        return self.tokens[min(self.pos + distance, len(self.tokens) - 1)][0]

    def take(self, token):
        if self.peek() != token:
            self.fail(f"expected {token!r}, found {self.peek()!r}")
        self.pos += 1

    def accept(self, token):
        if self.peek() != token:
            return False
        self.pos += 1
        return True

    def fail(self, message):
        raise SyntaxError(f"offset {self.tokens[self.pos][1]}: {message}")

    def identifier(self):
        name = self.peek()
        if not IDENT.fullmatch(name) or name in KEYWORDS:
            self.fail(f"expected identifier, found {name!r}")
        self.pos += 1
        return name

    def typed_binders(self, require_one=False):
        self.take("(")
        if require_one and self.peek() == ")":
            self.fail("expected at least one binder")
        if self.peek() != ")":
            self.binder()
            while self.accept(","):
                self.binder()
        self.take(")")

    def binder(self):
        self.identifier()
        self.take(":")
        self.expr()

    def names(self):
        self.take("(")
        if self.peek() != ")":
            self.identifier()
            while self.accept(","):
                self.identifier()
        self.take(")")

    def expr(self):
        if self.accept("fn"):
            self.typed_binders(require_one=True)
            self.take("=>")
            self.expr()
        elif self.accept("let"):
            self.identifier()
            if self.accept(":"):
                self.expr()
            self.take("=")
            self.expr()
            self.take("in")
            self.expr()
        elif self.accept("match"):
            self.expr()
            if self.accept("as"):
                self.identifier()
            if self.accept("in"):
                self.identifier()
                self.names()
            self.take("return")
            self.expr()
            self.take("{")
            while self.peek() != "}":
                self.identifier()
                if self.peek() == "(":
                    self.names()
                self.take("=>")
                self.expr()
                self.take(";")
            self.take("}")
        elif self.peek() == "(" and IDENT.fullmatch(self.peek(1)) and self.peek(2) == ":":
            self.take("(")
            self.binder()
            self.take(")")
            self.take("->")
            self.expr()
        else:
            self.atom()
            while self.accept("("):
                self.expr()
                while self.accept(","):
                    self.expr()
                self.take(")")
            if self.accept("->"):
                self.expr()

    def atom(self):
        if self.accept("("):
            self.expr()
            self.take(")")
        elif not (self.accept("Type") or self.accept("Prop")):
            self.identifier()

    def declaration(self):
        if self.accept("inductive"):
            name = self.identifier()
            if self.peek() == "(":
                self.typed_binders()
            self.take(":")
            self.expr()
            self.take("{")
            while self.peek() != "}":
                self.identifier()
                if self.peek() == "(":
                    self.typed_binders()
                self.take(":")
                self.expr()
                self.take(";")
            self.take("}")
        elif self.peek() in {"fn", "theorem"}:
            kind = self.peek()
            self.take(kind)
            name = self.identifier()
            self.typed_binders()
            self.take("->" if kind == "fn" else ":")
            self.expr()
            if self.accept("decreases"):
                self.identifier()
            self.take("=")
            self.expr()
            self.take(";")
        elif self.accept("test"):
            name = self.identifier()
            self.take("=")
            self.expr()
            self.take(";")
        else:
            self.fail(f"expected declaration, found {self.peek()!r}")
        return name

    def program(self):
        declarations = []
        while self.peek() != "<eof>":
            declarations.append(self.declaration())
        return declarations


if __name__ == "__main__":
    try:
        names = Parser(Path(sys.argv[1]).read_text(encoding="utf-8")).program()
        print(f"parsed {len(names)} declarations: {', '.join(names)}")
    except (OSError, IndexError, SyntaxError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
