# Build the player-code fixtures and their TowerRuntime integration tests.

function(fixture LIB_NAME FILE)
    add_player_code_library(${LIB_NAME} ${FILE} PREFIX ${LIB_NAME})
endfunction()


add_jit_calc_unittest(IntegrationTests PARTIAL_SOURCES_INTENDED IntegrationTests.cpp)
fixture(simple fixtures/simple.c)
fixture(add fixtures/add.c)
fixture(simple_cond fixtures/simple_cond.c)
fixture(fib fixtures/fib.c)
fixture(return_only fixtures/return_only.c)
target_link_libraries(IntegrationTests PRIVATE
    simple
    add
    simple_cond
    fib
    return_only
    TowerRuntime
)

# Compile Wasm through the same SRF3 pipeline used by the JIT, then link the
# generated objects as ordinary native code (no ORC in this test executable).
function(srf3_fixture WASM ENTRY OUT_OBJECT)
    set(LLVM_IR "${CMAKE_CURRENT_BINARY_DIR}/srf3-${ENTRY}.ll")
    add_custom_command(
        OUTPUT "${LLVM_IR}"
        COMMAND $<TARGET_FILE:srf3-driver> --emit=llvm-ir --entry=${ENTRY}
                "${WASM}" -o "${LLVM_IR}"
        DEPENDS srf3-driver "${WASM}"
        COMMENT "Generating SRF3 LLVM IR for ${ENTRY}"
        VERBATIM
    )
    llvm_to_object_file("${LLVM_IR}" OBJECT_FILE)
    set(${OUT_OBJECT} "${OBJECT_FILE}" PARENT_SCOPE)
endfunction()

srf3_fixture(
    "${PROJECT_SOURCE_DIR}/experiments/slow-roll-fibonacci-3/fixtures/fib.wasm"
    fib SRF3_FIB_OBJECT
)
# inc.wasm exports (func (param i32) (result i32) local.get 0 i32.const 1 i32.add).
srf3_fixture("${CMAKE_CURRENT_SOURCE_DIR}/fixtures/inc.wasm" inc SRF3_INC_OBJECT)
srf3_fixture(
    "${PROJECT_SOURCE_DIR}/experiments/slow-roll-fibonacci-3/fixtures/guest-calls.wasm"
    calls SRF3_CALLS_OBJECT
)
srf3_fixture(
    "${PROJECT_SOURCE_DIR}/experiments/slow-roll-fibonacci-3/fixtures/guest-recursion.wasm"
    recurse SRF3_RECURSION_OBJECT
)
srf3_fixture("${CMAKE_CURRENT_SOURCE_DIR}/fixtures/select-and-call.wasm"
    tick SRF3_SELECT_AND_CALL_OBJECT)

add_jit_calc_unittest(Srf3IntegrationTests PARTIAL_SOURCES_INTENDED
    Srf3IntegrationTests.cpp
    "${SRF3_FIB_OBJECT}" "${SRF3_INC_OBJECT}"
    "${SRF3_CALLS_OBJECT}" "${SRF3_RECURSION_OBJECT}"
    "${SRF3_SELECT_AND_CALL_OBJECT}"
)
target_link_libraries(Srf3IntegrationTests PRIVATE TowerRuntime)
