# Discover focused SRF4 tests and expose the driver and small fixture compiler.
import os
import shlex
import sys

import lit.formats
import lit.llvm
from lit.llvm.subst import ToolSubst

config.name = "SRF4"
config.test_format = lit.formats.ShTest()
config.suffixes = [".test"]
config.test_source_root = os.path.dirname(__file__)

lit.llvm.initialize(lit_config, config)
llvm_config = lit.llvm.llvm_config
llvm_config.use_default_substitutions()
llvm_config.add_tool_substitutions(
    [ToolSubst("srf4-driver", unresolved="fatal"),
     ToolSubst("jit-calc-opt", unresolved="fatal")],
    [config.srf4_tools_dir],
)
config.substitutions.extend([
    ("%srf4_driver", shlex.quote(os.path.join(config.srf4_tools_dir, "srf4-driver"))),
    ("%srf3_driver", shlex.quote(os.path.join(config.srf4_tools_dir, "srf3-driver"))),
    ("%jit_calc_opt", shlex.quote(os.path.join(config.srf4_tools_dir, "jit-calc-opt"))),
    ("%python", shlex.quote(sys.executable)),
])
for name, path in [("wat2wasm", config.srf4_wat2wasm)]:
    if path and os.path.isfile(path):
        config.available_features.add(name)
        config.substitutions.append(("%" + name, shlex.quote(path)))
