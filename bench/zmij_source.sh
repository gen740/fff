# Shared benchmark-only dependency. Callers set src before sourcing.
if [ ! -f "$src/zmij.cc" ]; then
  git clone -q --depth 1 --branch v1.2 https://github.com/vitaut/zmij.git "$src"
fi
if [ -e "$src/.git" ]; then
  test "$(git -C "$src" rev-parse HEAD)" = d1682cb47e67474319ed146d3ca2c0e1a70f9429
fi
