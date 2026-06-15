#pragma once

namespace arboris::hardware {

enum class ConstructMaterial { MercuryLiquid, SolidEter, NeuralLens };

void apply_dirac_shock_wave(ConstructMaterial material, float sdf_distance);

} // namespace arboris::hardware
