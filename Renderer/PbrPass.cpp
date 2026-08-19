#include "PbrPass.h"

#include "Material.h"

namespace ys
{
	bool PbrPass::Accepts(const Material& material) const
	{
		return material.IsPbr();
	}
}
