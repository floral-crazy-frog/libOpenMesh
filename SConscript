# SPDX-License-Identifier: MIT
from pathlib import Path
from SCons.Script import File
from building import DefineGroup, GetCurrentDir


root = Path(GetCurrentDir())
sources = (root / "cmake/OpenMeshSources.list").read_text(encoding="utf-8").splitlines()

group = DefineGroup(
    "OpenMesh", [File(source) for source in sources],
    ["SOC_SF32LB52X", "BF0_HCPU"],
    CPPPATH=[str(root / "include")],
    LOCAL_CCFLAGS=" -std=c11",
)
Return("group")
