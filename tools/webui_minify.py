"""Optional parser-based WebUI minification helpers."""
import re
import subprocess


def minify_script(match):
    """Use a real JS parser; preserve global names and disable mangling."""
    result = subprocess.run(
        ["terser", "--compress", "--ecma", "2020"],
        input=match[2], stdout=subprocess.PIPE, check=True,
    )
    if b"</script" in result.stdout.lower():
        raise ValueError("Minified script contains an HTML closing tag")
    return match[1] + result.stdout + match[3]


STYLE = re.compile(rb"(<style>)(.*?)(</style>)", re.DOTALL)


def minify_style(match):
    """Use the CSS parser CLI, without modifying source files."""
    result = subprocess.run(
        ["cleancss", "-O1"], input=match[2],
        stdout=subprocess.PIPE, check=True,
    )
    if b"</style" in result.stdout.lower():
        raise ValueError("Minified CSS contains an HTML closing tag")
    return match[1] + result.stdout + match[3]


