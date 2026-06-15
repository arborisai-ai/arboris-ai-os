// rppg — Translation units para compilação estática
#include "signal_processor.h"
// SignalProcessor é header-only — este TU garante que o símbolo exista no .a
namespace arboris::rppg {
    static_assert(sizeof(SignalProcessor) > 0, "SignalProcessor must be defined");
}
