# Build the player-code fixtures and their TowerRuntime integration tests.

function(fixture LIB_NAME FILE)
    add_player_code_library(${LIB_NAME} ${FILE} PREFIX ${LIB_NAME})
endfunction()


add_jit_calc_unittest(IntegrationTests IntegrationTests.cpp)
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
