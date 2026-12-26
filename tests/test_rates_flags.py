#!/usr/bin/env python3
"""Check the build flags of the currency screen and of the crypto screen.

Each of the two screens can be left out of a build on its own
(docs/BUILD.md). This test reads platformio.ini and the C++ sources:

1. every published build has both screens: no build sets
   USP_MINI_CURRENCY or USP_MINI_CRYPTO to 0;
2. everything that downloads, draws or reports the rates sits inside
   "#if USP_MINI_CURRENCY", and the same for the crypto prices and
   "#if USP_MINI_CRYPTO": a build without a screen asks for nothing;
3. step 2 itself finds a line that has lost its guard.

Run: python3 tests/test_rates_flags.py (no device, no network).
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_fuel_boards import read_envs  # noqa: E402

SRC = Path(__file__).resolve().parents[1] / "src"
FILES = ("MiniClient.cpp", "MiniClient.h", "MiniMode.cpp", "WebPortal.cpp")
# Names that only the code of one screen uses.
WORDS = {
    "USP_MINI_CURRENCY": re.compile(
        r"\b(kCurrencyUrls|CurrencySink|CurrencyRates|(set|service|draw)Currency|"
        r"currencyDue|expireRates|monoTooLarge|currencyTitle|miniCurrencyError)\b"),
    "USP_MINI_CRYPTO": re.compile(
        r"\b(tickerSession|TickerSink|CryptoRates|(set|service|expire|draw)Crypto|"
        r"cryptoDue|cryptoTitle|cryptoRevision|miniCryptoError)\b"),
}


def unguarded_lines(name, text, flag):
    """The lines with a word of `flag` that are not inside "#if flag"."""
    errors, stack = [], []
    for number, line in enumerate(text.splitlines(), 1):
        code = line.split("//")[0].strip()
        if code.startswith("#if"):
            stack.append(code == f"#if {flag}")
        elif code.startswith(("#else", "#elif")) and stack:
            stack[-1] = False
        elif code.startswith("#endif") and stack:
            stack.pop()
        elif WORDS[flag].search(code) and not any(stack):
            errors.append(f"{name}:{number}: used without #if {flag}")
    return errors


def check_rule():
    """Step 3: a word outside its block or in "#else" is found."""
    flag = "USP_MINI_CRYPTO"
    good = f"#if {flag}\nserviceCrypto();\n#endif\n"
    bad = ("serviceCrypto();\n", f"#if {flag}\n#else\nserviceCrypto();\n#endif\n",
           "#if USP_MINI_CURRENCY\nserviceCrypto();\n#endif\n")
    if unguarded_lines("good", good, flag) or \
            not all(unguarded_lines("bad", text, flag) for text in bad):
        return ["unguarded_lines() misses a line without its guard"]
    return []


def main():
    """Run the checks; print each problem; exit code 1 on any."""
    errors = check_rule()
    for name, flags in read_envs().items():
        errors += [f"{name}: sets {flag}=0" for flag in WORDS if f"{flag}=0" in flags]
    for name in FILES:
        text = (SRC / name).read_text(encoding="utf-8")
        for flag, words in WORDS.items():
            errors += unguarded_lines(name, text, flag)
            if name == "MiniClient.cpp" and not words.search(text):
                errors.append(f"{name}: no code of {flag} found, update WORDS")
    for error in errors:
        print("FAILED:", error)
    print("FAILED" if errors else "all passed")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
