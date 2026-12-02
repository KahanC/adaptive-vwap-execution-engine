cmake_minimum_required(VERSION 3.16)

project(
    AdaptiveVWAPExecutionEngine
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(
    execution_engine
    src/main.cpp
)

target_include_directories(
    execution_engine
    PRIVATE
    ${PROJECT_SOURCE_DIR}/include
)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(
        execution_engine
        PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()

# Automated testing
include(CTest)

if(BUILD_TESTING)
    add_executable(
        test_engine
        tests/test_engine.cpp
    )

    add_test(
        NAME BasicOrderInvariants
        COMMAND test_engine
    )
endif()

if(BUILD_TESTING)
    add_executable(
        test_order
        tests/test_order.cpp
    )

    target_include_directories(
        test_order
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    add_test(
        NAME ParentOrderValidation
        COMMAND test_order
    )
endif()

if(BUILD_TESTING)
    add_executable(
        test_child_order
        tests/test_child_order.cpp
    )

    target_include_directories(
        test_child_order
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    add_test(
        NAME ChildOrderValidation
        COMMAND test_child_order
    )
endif()

if(BUILD_TESTING)
    add_executable(
        test_schedule
        tests/test_schedule.cpp
    )

    target_include_directories(
        test_schedule
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    add_test(
        NAME ScheduleValidation
        COMMAND test_schedule
    )
endif()

if(BUILD_TESTING)
    add_executable(
        test_market
        tests/test_market.cpp
    )

    target_include_directories(
        test_market
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    add_test(
        NAME MarketSnapshotValidation
        COMMAND test_market
    )
endif()

if(BUILD_TESTING)
    add_executable(
        test_market_sequence
        tests/test_market_sequence.cpp
    )

    target_include_directories(
        test_market_sequence
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    add_test(
        NAME MarketSequenceValidation
        COMMAND test_market_sequence
    )
endif()

if(BUILD_TESTING)
    add_executable(
        test_fill
        tests/test_fill.cpp
    )

    target_include_directories(
        test_fill
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    add_test(
        NAME ExecutionFillValidation
        COMMAND test_fill
    )
endif()

if(BUILD_TESTING)
    add_executable(
        test_metrics
        tests/test_metrics.cpp
    )

    target_include_directories(
        test_metrics
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    add_test(
        NAME ExecutionMetricsValidation
        COMMAND test_metrics
    )
    add_executable(
    test_twap
    tests/test_twap.cpp
    )

    target_include_directories(
        test_twap
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    add_test(
        NAME TWAPScheduleValidation
        COMMAND test_twap
    )
    add_executable(test_vwap
    tests/test_vwap.cpp
    )

    target_include_directories(test_vwap
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    add_test(
        NAME VWAPScheduleValidation
        COMMAND test_vwap
    )
endif()

# Adaptive VWAP scheduler tests
if(BUILD_TESTING)
    add_executable(
        test_adaptive_vwap
        tests/test_adaptive_vwap.cpp
    )

    target_include_directories(
        test_adaptive_vwap
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    add_test(
        NAME AdaptiveVWAPScheduleValidation
        COMMAND test_adaptive_vwap
    )
endif()


if(BUILD_TESTING)
    add_executable(
        test_adaptive_vwap_edge
        tests/test_adaptive_vwap_edge.cpp
    )

    target_include_directories(
        test_adaptive_vwap_edge
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    add_test(
        NAME AdaptiveVWAPEdgeCaseValidation
        COMMAND test_adaptive_vwap_edge
    )
endif()

# Execution simulator tests
if(BUILD_TESTING)
    add_executable(test_simulator
        tests/test_simulator.cpp
    )

    target_include_directories(test_simulator PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    )

    target_compile_options(test_simulator PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -Wconversion
    )

    add_test(
        NAME ExecutionSimulatorValidation
        COMMAND test_simulator
    )

    add_executable(
        test_constrained_simulator
        tests/test_constrained_simulator.cpp
    )

    target_include_directories(
        test_constrained_simulator
        PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    )

    target_compile_options(
        test_constrained_simulator
        PRIVATE
        -Wall -Wextra -Wpedantic -Wconversion
    )

    add_test(
        NAME ConstrainedExecutionSimulatorValidation
        COMMAND test_constrained_simulator
    )
endif()

# Market impact model tests
if(BUILD_TESTING)
    add_executable(
        test_market_impact
        tests/test_market_impact.cpp
    )

    target_include_directories(
        test_market_impact
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    target_compile_options(
        test_market_impact
        PRIVATE
        -Wall -Wextra -Wpedantic -Wconversion
    )

    add_test(
        NAME MarketImpactModelValidation
        COMMAND test_market_impact
    )

    add_executable(
        test_market_impact_integration
        tests/test_market_impact_integration.cpp
    )

    target_include_directories(
        test_market_impact_integration
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    target_compile_options(
        test_market_impact_integration
        PRIVATE
        -Wall -Wextra -Wpedantic -Wconversion
    )

    add_test(
        NAME MarketImpactIntegrationValidation
        COMMAND test_market_impact_integration
    )
endif()

# Carry-forward execution tests
if(BUILD_TESTING)
    add_executable(
        test_carry_forward
        tests/test_carry_forward.cpp
    )

    target_include_directories(
        test_carry_forward
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    target_compile_options(
        test_carry_forward
        PRIVATE
        -Wall -Wextra -Wpedantic -Wconversion
    )

    add_test(
        NAME CarryForwardExecutionValidation
        COMMAND test_carry_forward
    )
endif()

# Causal adaptive execution tests
if(BUILD_TESTING)
    add_executable(
        test_causal_execution
        tests/test_causal_execution.cpp
    )

    target_include_directories(
        test_causal_execution
        PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    target_compile_options(
        test_causal_execution
        PRIVATE
        -Wall -Wextra -Wpedantic -Wconversion
    )

    add_test(
        NAME CausalExecutionValidation
        COMMAND test_causal_execution
    )
endif()

# Unified benchmark validation
if(BUILD_TESTING)
    foreach(target IN ITEMS
        test_benchmark_metrics
        test_benchmark
        test_benchmark_edge
    )
        add_executable(${target} tests/${target}.cpp)

        target_include_directories(
            ${target} PRIVATE ${PROJECT_SOURCE_DIR}/include
        )

        target_compile_options(
            ${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wconversion
        )
    endforeach()

    add_test(
        NAME BenchmarkMetricsValidation
        COMMAND test_benchmark_metrics
    )

    add_test(
        NAME UnifiedBenchmarkValidation
        COMMAND test_benchmark
    )

    add_test(
        NAME BenchmarkEdgeCaseValidation
        COMMAND test_benchmark_edge
    )
endif()

# Synthetic stochastic market validation
if(BUILD_TESTING)
    foreach(target IN ITEMS
        test_synthetic_config
        test_stochastic_dynamics
        test_market_microstructure
        test_synthetic_market
        test_synthetic_market_edge
    )
        add_executable(
            ${target}
            tests/${target}.cpp
        )

        target_include_directories(
            ${target}
            PRIVATE
            ${PROJECT_SOURCE_DIR}/include
        )

        target_compile_options(
            ${target}
            PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
        )
    endforeach()

    add_test(
        NAME SyntheticMarketConfigValidation
        COMMAND test_synthetic_config
    )

    add_test(
        NAME StochasticDynamicsValidation
        COMMAND test_stochastic_dynamics
    )

    add_test(
        NAME MarketMicrostructureValidation
        COMMAND test_market_microstructure
    )

    add_test(
        NAME SyntheticMarketIntegrationValidation
        COMMAND test_synthetic_market
    )

    add_test(
        NAME SyntheticMarketEdgeCaseValidation
        COMMAND test_synthetic_market_edge
    )
endif()

# Monte Carlo execution research engine
find_package(Threads REQUIRED)

add_executable(
    monte_carlo_engine
    src/monte_carlo_main.cpp
)

target_include_directories(
    monte_carlo_engine
    PRIVATE ${PROJECT_SOURCE_DIR}/include
)

target_compile_options(
    monte_carlo_engine
    PRIVATE -Wall -Wextra -Wpedantic -Wconversion
)

target_link_libraries(
    monte_carlo_engine
    PRIVATE Threads::Threads
)

if(BUILD_TESTING)
    add_executable(
        test_monte_carlo
        tests/test_monte_carlo.cpp
    )

    target_include_directories(
        test_monte_carlo
        PRIVATE ${PROJECT_SOURCE_DIR}/include
    )

    target_compile_options(
        test_monte_carlo
        PRIVATE -Wall -Wextra -Wpedantic -Wconversion
    )

    target_link_libraries(
        test_monte_carlo
        PRIVATE Threads::Threads
    )

    add_test(
        NAME MonteCarloResearchValidation
        COMMAND test_monte_carlo
    )
endif()

# Parameter sensitivity research
add_executable(
    parameter_sweep
    src/parameter_sweep.cpp
)

target_include_directories(
    parameter_sweep
    PRIVATE ${PROJECT_SOURCE_DIR}/include
)

target_compile_options(
    parameter_sweep
    PRIVATE -Wall -Wextra -Wpedantic -Wconversion
)

# Enhanced causal execution validation
if(BUILD_TESTING)
    add_executable(
        test_causal_enhancements
        tests/test_causal_enhancements.cpp
    )

    target_include_directories(
        test_causal_enhancements
        PRIVATE ${PROJECT_SOURCE_DIR}/include
    )

    target_compile_options(
        test_causal_enhancements
        PRIVATE -Wall -Wextra -Wpedantic -Wconversion
    )

    add_test(
        NAME CausalEnhancementValidation
        COMMAND test_causal_enhancements
    )
endif()

# Preserve assertions in optimized test builds
# Production executables retain their normal Release flags.
if(BUILD_TESTING)
    get_property(
        project_targets
        DIRECTORY
        PROPERTY BUILDSYSTEM_TARGETS
    )

    foreach(target IN LISTS project_targets)
        if(target MATCHES "^test_")
            if(MSVC)
                target_compile_options(
                    ${target} PRIVATE /UNDEBUG
                )
            else()
                target_compile_options(
                    ${target} PRIVATE -UNDEBUG
                )
            endif()
        endif()
    endforeach()
endif()

# Parallel enhanced execution optimization
add_executable(
    enhanced_parameter_sweep
    src/enhanced_parameter_sweep.cpp
)

target_include_directories(
    enhanced_parameter_sweep
    PRIVATE ${PROJECT_SOURCE_DIR}/include
)

target_compile_options(
    enhanced_parameter_sweep
    PRIVATE -Wall -Wextra -Wpedantic -Wconversion
)

target_link_libraries(
    enhanced_parameter_sweep
    PRIVATE Threads::Threads
)

# Execution trajectory research exporter
add_executable(
    trajectory_export
    src/trajectory_export.cpp
)

target_include_directories(
    trajectory_export
    PRIVATE ${PROJECT_SOURCE_DIR}/include
)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(
        trajectory_export
        PRIVATE -Wall -Wextra -Wpedantic -Wconversion
    )
endif()
