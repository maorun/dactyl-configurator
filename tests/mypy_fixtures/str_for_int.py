"""Negative fixture for the mypy check: mypy must reject this file (str passed where int is expected).

Not part of the mypy file list in mypy.ini. CI and tests/test_server.py run mypy on it and expect a failure."""
from server_cpp import validate_int

validate_int(5, "0", 10, "field")
