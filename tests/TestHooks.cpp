// Exercise the real CommonLib E8/E9 installation against private copies.
#include "../src/Plugin.cpp"
bool testPatch(const release::Profile& p, std::uintptr_t base)
{
	using namespace hpdf;
	auto             layout = p.runtime == release::profile163.runtime ? sites::Layout::OG : sites::Layout::NGAE;
	sites::Addresses a{};
	const auto&      o = sites::offsets[static_cast<unsigned>(layout)];
	a[sites::DoCut] = base + p.shape.site - o.shapeCall;
	a[sites::TechniqueRun] = base + p.tail - o.tailJump;
	a[sites::PerShape] = base + p.shape.target;
	a[sites::SetComputeConstants] = base + p.upload.target;
	a[sites::RunComputeShader] = base + p.run;
	a[sites::Renderer] = base + p.renderer;
	a[sites::TlsIndex] = base + p.tlsIndex;
	a[sites::SegmentGetter] = base + p.getter;
	SetInstalled(false);
	REL::Trampoline pool;
	pool.set_trampoline(reinterpret_cast<void*>(base + p.imageSize), 128);
	auto bad = a;
	bad[sites::RunComputeShader]++;
	if (patch(layout, bad, pool))
		return false;
	return patch(layout, a, pool);
}
