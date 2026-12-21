"""Run from the repo root. Keep the seed-740 corpus and byte display stable."""

import ast
import subprocess


def run(*args):
    return subprocess.check_output(["./fuzz", *args])


assert run("--skip", "5", "-n", "1") == b'"3"\n'
assert run("--skip", "56", "--raw") == b"-78\x0029"
assert run("--skip", "253", "--type", "int64", "--stages", "-n", "1") == (
    b'partial "976559713" -> "976559\\x0013"\n'
)
assert run("--seed", "739", "-n", "10") != run("--seed", "740", "-n", "10")
assert run("--type", "float", "--to-chars", "-n", "2") == (
    b'whole   "-153732.393"  output "-153732.39"\npartial "-13@5674"  output "-13"\n'
)
assert run("--type", "float", "--to-chars", "--skip", "6", "-n", "1") == (
    b'whole   "-0"  output "-0"\n'
)
assert run("--type", "int64", "--to-chars", "--skip", "253", "-n", "1") == (
    b'partial "976559\\x0013"  output "976559"\n'
)
for kind, reason in (("double", "range"), ("scientific", "invalid")):
    errors = run("--type", kind, "--filter", reason, "--to-chars", "-n", "100")
    assert errors and all(s.endswith(b"  skipped") for s in errors.splitlines())

# Check the structure instead of freezing the exact count for every digit.
lengths = set()
for line in run("--seed", "740", "--stages", "--full", "-n", "4096").splitlines():
    before, after = (ast.literal_eval("b" + s) for s in line.decode().split(" -> "))
    assert len(before) == len(after)
    lengths.add(len(after))
    assert not before or before.removeprefix(b"-").isdigit()
    changes = [i for i, pair in enumerate(zip(before, after)) if pair[0] != pair[1]]
    assert len(changes) <= 1
    if changes:
        i = changes[0]
        assert 0 < i < len(after) - 1
        assert after[i-1:i].isdigit() and after[i+1:i+2].isdigit()
        assert not after[i:i+1].isdigit()
assert lengths == set(range(65))
digits = run("--length", "1", "--count", "10000").splitlines()
assert set(digits) == {f'"{i}"'.encode() for i in range(10)}
# Check actual parser outcomes, including every prefix of each generated run.
for kind in ("int32", "uint32", "int64", "uint64", "uint64_hex", "float",
             "double", "json", "fixed", "scientific", "fortran"):
    for seed in ("740", "42"):
        args = ("--type", kind, "--seed", seed)
        rows = run(*args, "--count", "4096").splitlines()
        assert len(rows) == 4096
        assert rows[47:70] == run(*args, "--skip", "47", "-n", "23").splitlines()
        ranges = 0
        for n, line in enumerate(rows, 1):
            ranges += line.startswith(b"range ")
            assert ranges * 10 <= n, (kind, seed, n)
        assert ranges == 0 if kind == "fixed" else ranges > 0

# Sign and rounding hints keep the input sequence fixed. All short profiles
# include at most 10% misses, even at the start of a small replay.
for kind in ("float", "double"):
    base = ("--type", kind, "--seed", "740")
    normal = run(*base, "-n", "4096")
    short = run(*base, "--hint", "short_numbers", "-n", "4096")
    for flags in ("none", "unpredictable_sign", "assume_round_to_nearest",
                  "unpredictable_sign,assume_round_to_nearest"):
        assert normal == run(*base, "--hint", flags, "-n", "4096")
        both = "short_numbers" if flags == "none" else "short_numbers," + flags
        assert short == run(*base, "--hint", both, "-n", "4096")
    for seed in ("740", "42"):
        args = ("--type", kind, "--seed", seed, "--hint", "short_numbers")
        rows = run(*args, "-n", "4096").splitlines()
        assert rows[51:92] == run(*args, "--skip", "51", "-n", "41").splitlines()
        misses = 0
        lengths = set()
        for n, line in enumerate(rows, 1):
            label, quoted = line.split(None, 1)
            token = ast.literal_eval(quoted.decode("ascii"))
            if label != b"whole" or len(token) > 8:
                misses += 1
            else:
                lengths.add(len(token))
            assert misses * 10 <= n
        assert misses and lengths == set(range(1, 9))

for args in (["--count", "-1"], ["--type", "unknown"], ["--raw", "--stages"],
             ["--to-chars"], ["--type", "int64", "--raw", "--to-chars"],
             ["--hint", "short_numbers"], ["--type", "float", "--hint", "bogus"],
             ["--type", "int64", "--hint", "short_numbers"]):
    assert subprocess.run(["./fuzz", *args], capture_output=True).returncode == 2
print("Fuzz input previews and lengths and typed range limits passed")
