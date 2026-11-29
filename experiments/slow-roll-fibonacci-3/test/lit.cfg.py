# Discover experiment-local driver tests and resolve tools from the build.

import os

import lit.formats
import lit.llvm
from lit.llvm.subst import ToolSubst

config.name = "SRF3"
config.test_format = lit.formats.ShTest()
config.suffixes = [".test"]
config.test_source_root = os.path.dirname(__file__)

lit.llvm.initialize(lit_config, config)
llvm_config = lit.llvm.llvm_config
llvm_config.use_default_substitutions()
llvm_config.add_tool_substitutions(
    [ToolSubst("srf3-driver", unresolved="fatal")], [config.srf3_tools_dir]
)
