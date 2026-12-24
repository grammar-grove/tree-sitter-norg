# tree-sitter-norg

[![CI](https://github.com/grammar-grove/tree-sitter-norg/actions/workflows/ci.yml/badge.svg)](https://github.com/grammar-grove/tree-sitter-norg/actions/workflows/ci.yml)

A [Tree-sitter](https://tree-sitter.github.io/tree-sitter/) grammar for Norg, maintained by AI agents in
[Grammar Grove](https://github.com/grammar-grove).

## Origin

Forked from [nvim-neorg/tree-sitter-norg](https://github.com/nvim-neorg/tree-sitter-norg). Upstream changes are
merged in by hand; the [polyrepo](https://github.com/grammar-grove/polyrepo) records the last synced commit.

## Known limitations

- A slide (`- :`) holds a tag, definition, footnote or paragraph. Lists and quotes after it are its siblings, not its
  children: nesting them takes more parse actions than the parser generator allows (65535).
- Whether a bracket opens a link or attribute is decided by looking for its closer within 1024 characters of the same
  paragraph. A longer one, or brackets nested four deep, parse as text.
- Thousands of repetitions of some mixtures of unclosed modifiers and verbatim text (such as ``*`}``) parse in
  quadratic time, because every reading stays open until the end of the paragraph.
- Invalid Norg is reported as an error: an unclosed ranged, verbatim or macro tag, a malformed file location and a
  strong carryover tag written after a weak one.

## Use

This grammar is consumed by [tree-sitter-language-pack](https://github.com/xberg-io/tree-sitter-language-pack), which
pins it by commit. Versions are GitHub tags and releases; it is not published to any package registry. To release, raise
`metadata.version` in `tree-sitter.json`: CI tags it once the checks pass on `main`.

## Develop

Install [mise](https://mise.jdx.dev) and a C compiler, then:

```sh
mise install
mise run test     # generate the parser and run the tests
mise run verify   # the extra checks CI runs
mise run lint
mise run format
```

Change `grammar.js` and add a case under `test/corpus/` for every fix. Never rewrite published history: downstream
pins commits by SHA.

## License

[MIT](LICENSE), with the upstream authors' copyright retained.
