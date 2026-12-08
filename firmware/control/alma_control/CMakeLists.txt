# Alma product-control component: remote diagnostics + remote console.
# Command-only: no source files of its own. The implementation lives in
# integration/alma_control_extension.inc, which the SDK compiles once as
# part of its shared control session (main/noise_control.cpp) — see
# esp32/docs/product-integration.md in the SDK. It is selected in
# scripts/build-alma.sh via -DPRODUCT_CONTROL_COMPONENT=alma_control and
# the matching -DPRODUCT_CONTROL_EXTENSION_HEADER / _IMPL.
idf_component_register(INCLUDE_DIRS "integration")
