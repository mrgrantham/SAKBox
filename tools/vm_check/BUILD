load("@rules_python//python:py_library.bzl", "py_library")
load("@rules_python//python:py_test.bzl", "py_test")

# Runs in the Windows VM (see README.md); here so its listing of the
# checkout is tested
py_library(
    name = "windows_run",
    srcs = ["windows_run.py"],
    imports = ["."],  # imported as `windows_run`
)

py_test(
    name = "windows_run_test",
    size = "small",
    srcs = ["windows_run_test.py"],
    deps = [":windows_run"],
)
