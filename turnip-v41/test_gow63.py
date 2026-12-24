"""Regression guards for the offline Turnip compiler path."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent
shader62 = (ROOT / "gow62.h").read_text()
apply = (ROOT / "apply_gow49.py").read_text()
schedule61 = (ROOT / "gow61.h").read_text()
assert "if (mode>1) return nullptr;" in shader62
assert "std::array<nir_shader*,2> candidates62{};" in apply
assert "for(unsigned id:{7u,17u,24u,19u,33u})" in schedule61
assert "38u" not in schedule61
print("R63 offline compiler guard: GOW61 backend candidate 38 removed; R62 modes 0-1 retained")
