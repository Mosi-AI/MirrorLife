# SPDX-License-Identifier: Apache-2.0
"""UE 5.9 Python entry point. See README.md for usage inside the editor."""

from pathlib import Path
import sys

if __name__ == "__main__":
    here = str(Path(__file__).resolve().parent)
    if here not in sys.path:
        sys.path.insert(0, here)
    from ml_editor import export

    export(sys.argv[1:])
