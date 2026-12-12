#pragma once

// Shared by the version resource, About, diagnostics and update checks.
#define FLOWGPT_VERSION_NUMBERS 1,4,7,0
#define FLOWGPT_VERSION "1.4.7"
#define FLOWGPT_WIDEN_IMPL(value) L##value
#define FLOWGPT_WIDEN(value) FLOWGPT_WIDEN_IMPL(value)
#define FLOWGPT_VERSION_WIDE FLOWGPT_WIDEN(FLOWGPT_VERSION)
