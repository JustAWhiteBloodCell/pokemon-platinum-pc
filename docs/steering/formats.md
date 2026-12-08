# Formats

For parsers in `src/rom/`, `src/fs/` and `src/formats/`, and checkers in `tools/re/`. [code.md](code.md) applies too.

- **ROM data is hostile input.** Every read is bounds-checked and returns an error naming the file and the offset.
  No read past an end, no trust in a count or an offset from the data.
- **A parser returns plain structs.** No drawing, no game rules, no caching in a parser. Conversion to engine assets
  is `src/convert/`.
- **Field offsets and sizes are named**: `kHeaderSize`, `kEntryStride`, with the layout in the format's RE doc.
- **A format is `confirmed`** when its checker in `tools/re/` passes on every such file of the ROM. The checker's
  claims match the doc's.
- **Tests use synthetic fixtures** built in the test. Each parser has tests for good input, truncated input and
  corrupt counts or offsets.
- **Cache keys** are the source hash, the converter's name and version, and its options. A converter change bumps its
  version.
