"""Build the profiler's address ranges from the same map as the recompiler."""
import json
from pathlib import Path
import tomllib

root = Path(__file__).resolve().parent
with (root / "gauntlet.syms.toml").open("rb") as src:
    sections = tomllib.load(src)["section"]
symbols = sorted((fn["vram"], fn["vram"] + fn["size"], fn["name"])
                 for section in sections for fn in section["functions"] if fn["size"])
if any(end > right for (_, end, _), (right, _, _) in zip(symbols, symbols[1:])):
    raise ValueError("Guest function ranges overlap")
out = root.parent / "trace_symbols.inc"
data = "".join(f"    {{0x{start:08X}u,0x{end:08X}u,{json.dumps(name)}}},\n"
               for start, end, name in symbols)
if not out.is_file() or out.read_text() != data:
    out.write_text(data)
