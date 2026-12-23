# CI firmware size evidence

Every firmware matrix job saves a `size-report-<variant>` JSON artifact
before the incremental rebuild check. It identifies the exact tested
commit (trial merge on a PR), static RAM, linked flash, binary and slot
sizes, free bytes, current flash-floor verdict, compressed web page,
allocated ELF sections, and 30 largest named symbols. A null page means
the image has no settings page (e.g. loader).

On a PR with an existing base build, the same report contains its base
commit and measurements, signed changes, and the 30 largest symbol
changes by absolute size. A new variant is explicitly marked
`new_variant`; pushes and manual runs are `not_applicable`. Missing
or broken input fails the report rather than silently recording zero.

Symbol sizes are not additive; aliases and overlapping symbols can
describe the same bytes. Static RAM is not runtime heap or stack.
The existing limits and failure gates are unchanged.

Download the artifacts from the CI run. To generate a local snapshot:

```sh
python3 tools/report_build_size.py --variant usp_mini_c2_noshelly \
    --commit "$(git rev-parse HEAD)" --root . --log build.log \
    --output size-report.json
```

For a comparison, also provide `--base-commit`, `--base-log` and
`--base-root` pointing to the equivalent base build.
