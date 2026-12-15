"""Negative fixture for the mypy check: mypy must reject this file (an int passed as the status callback).

Not part of the mypy file list in mypy.ini. tests/test_server.py runs mypy on it and expects a failure."""
from server_device import generate_git_hash

generate_git_hash(42)
