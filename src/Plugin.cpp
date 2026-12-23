// F4SE entry point (CommonLibF4): resolves Address Library IDs, verifies every
// interception contract in src/Sites.h and installs the three hooks.
// Require an exact reviewed image profile in addition to Address Library IDs.
#include "F4SE/F4SE.h"
#include "REX/W32/KERNEL32.h"
#include <filesystem>
#include <fstream>

#include "Runtime.h"
#include "Sites.h"
#ifdef HPDF_EXPERIMENTAL
#	include "NgLive.h"
#endif

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <span>

namespace hpdf
{
	void WriteLogLine(const char* text) noexcept
	{
		try {
			REX::INFO("{}", text);
		} catch (...) {
		}
	}

	namespace
	{
		// The pinned IDDB calls REX::FAIL on missing or malformed databases. Read
		// Fallout 4 v0 pairs directly so the plugin can decline without terminating.
		bool resolveIds(const F4SE::LoadInterface* api, sites::Layout layout, sites::Addresses& a)
		{
			const auto module = REX::FModule::GetExecutingModule();
			const auto path = std::filesystem::path(REX::FModule::GetCurrentModule().GetFileName()).parent_path() /
			                  ("version-" + api->RuntimeVersion().string("-") + ".bin");
			std::ifstream file(path, std::ios::binary | std::ios::ate);
			if (!file)
				return false;
			const auto size = file.tellg();
			file.seekg(0);
			return sites::readIds(file, size, layout, module.GetBaseAddress(), a);
		}

		// The site holds a rel32 call/jmp into a trampoline stub "FF 25 00000000 <hook>".
		bool redirected(std::uintptr_t site, std::uint8_t opcode, std::uintptr_t hook) noexcept
		{
			std::uint8_t op{};
			std::int32_t disp{};
			if (!ReadMemory(site, &op, 1) || op != opcode || !ReadMemory(site + 1, &disp, 4))
				return false;
			const auto                            stub = site + 5 + static_cast<std::intptr_t>(disp);
			std::array<std::uint8_t, 6>           jmp{};
			std::uintptr_t                        target{};
			constexpr std::array<std::uint8_t, 6> expected{ 0xFF, 0x25, 0, 0, 0, 0 };
			return ReadMemory(stub, jmp.data(), jmp.size()) && jmp == expected && ReadMemory(stub + 6, &target, sizeof(target)) && target == hook;
		}

		// Commit all three redirects together. The trampoline can be shared
		// with other plugins, so restore only our five-byte sites on failure.
		// Forwarding targets are initialized first and activation comes last.
		bool patch(sites::Layout layout, const sites::Addresses& a, REL::Trampoline& trampoline)
		{
			const auto h = sites::hooks(layout, a);
			ConfigureRuntime({ a[sites::PerShape], a[sites::SetComputeConstants], a[sites::RunComputeShader], a[sites::Renderer], h.callerReturn, a[sites::TlsIndex], a[sites::SegmentGetter] });

			const std::array<std::uintptr_t, 3>        siteList{ h.shapeSite, h.uploadSite, h.tailSite };
			std::array<std::array<std::uint8_t, 5>, 3> saved{};
			for (unsigned i = 0; i < 3; ++i)
				std::memcpy(saved[i].data(), reinterpret_cast<const void*>(siteList[i]), 5);

			const auto shapeHook = reinterpret_cast<std::uintptr_t>(&ShapeHook);
			const auto uploadHook = reinterpret_cast<std::uintptr_t>(&UploadHook);
			const auto runHook = reinterpret_cast<std::uintptr_t>(&RunHook);
			if (trampoline.free_size() < 3 * 14) {
				WriteLogLine("F4SE trampoline missing or too small");
				return false;
			}
			// This pinned trampoline allocates contiguous 14-byte branch stubs.
			// Reject unreachable pools before any rel32 narrowing or instruction write.
			const auto next = reinterpret_cast<std::intptr_t>(trampoline.allocate(std::size_t{ 0 }));
			for (auto site : siteList) {
				const auto delta = next - static_cast<std::intptr_t>(site + 5);
				if (delta < INT32_MIN || delta > INT32_MAX - 42) {
					WriteLogLine("F4SE trampoline outside branch range");
					return false;
				}
			}
			auto flush = []() { return REX::W32::FlushInstructionCache(REX::W32::GetCurrentProcess(), nullptr, 0); };
			bool ok = false;
			try {
				ok = trampoline.write_call<5>(h.shapeSite, shapeHook) == a[sites::PerShape];
				ok = trampoline.write_call<5>(h.uploadSite, uploadHook) == a[sites::SetComputeConstants] && ok;
				ok = trampoline.write_jmp<5>(h.tailSite, runHook) == a[sites::RunComputeShader] && ok;
				ok = ok && flush() && redirected(h.shapeSite, 0xE8, shapeHook) && redirected(h.uploadSite, 0xE8, uploadHook) && redirected(h.tailSite, 0xE9, runHook);
			} catch (...) {
				ok = false;
			}
			if (!ok) {
				for (unsigned i = 0; i < 3; ++i)
					REL::WriteSafe(siteList[i], saved[i].data(), saved[i].size());
				bool restored = flush();
				for (unsigned i = 0; i < 3; ++i)
					restored &= !std::memcmp(reinterpret_cast<const void*>(siteList[i]), saved[i].data(), 5);
				WriteLogLine(restored ? "Hook installation failed verification; original instructions restored" :
										"Hook rollback incomplete; correction remains disabled");
				return false;
			}
			SetInstalled(true);
			WriteLogLine("Three correction hooks installed");
			return true;
		}
#ifdef HPDF_EXPERIMENTAL
		bool installLive(const F4SE::LoadInterface* api, bool verbose)
		{
			const auto    name = "version-" + api->RuntimeVersion().string("-") + ".bin";
			const auto    path = std::filesystem::path(REX::FModule::GetCurrentModule().GetFileName()).parent_path() / name;
			std::ifstream input(path, std::ios::binary | std::ios::ate);
			ng::Table     table;
			const auto    length = input.tellg();
			input.seekg(0);
			if (!input || !table.load(input, length)) {
				WriteLogLine(("NG missing or invalid Address Library " + name + "; zero hooks").c_str());
				return false;
			}
			sites::Addresses a{};
			if (!ng::validate(table, REX::FModule::GetExecutingModule().GetBaseAddress(),
					ReadMemory, WriteLogLine, verbose, a))
				return false;
			WriteLogLine("NG live contracts passed; shader validation pending");
			return patch(sites::Layout::NGAE, a, REL::GetTrampoline());
		}
#endif
		bool install(const F4SE::LoadInterface* api, const release::Profile& profile)
		{
			const auto       layout = profile.runtime == release::profile163.runtime ? sites::Layout::OG : sites::Layout::NGAE;
			sites::Addresses a{};
			if (!resolveIds(api, layout, a)) {
				WriteLogLine("Missing or invalid runtime Address Library or ID; no hooks installed");
				return false;
			}
			if (const char* failure = sites::verifyProfile(profile, REX::FModule::GetExecutingModule().GetBaseAddress(), a, ReadMemory)) {
				WriteLogLine(std::format("Runtime contract rejected ({}); zero hooks installed", failure).c_str());
				return false;
			}
			return patch(layout, a, REL::GetTrampoline());
		}
	}  // namespace
}  // namespace hpdf

// OG F4SE (0.6.x) loads plugins that answer this query; NG/AE F4SE reads F4SEPlugin_Version.
F4SE_PLUGIN_QUERY(const F4SE::QueryInterface* a_f4se, F4SE::PluginInfo* a_info)
{
	if (!a_info || !a_f4se || a_f4se->IsEditor())
		return false;
#ifdef HPDF_EXPERIMENTAL
	if (!release::accepts(a_f4se->RuntimeVersion().pack(), a_f4se->F4SEVersion().pack()))
		return false;
#else
	const auto* profile = release::select(a_f4se->RuntimeVersion().pack());
	if (!profile || a_f4se->F4SEVersion().pack() < profile->minF4se)
		return false;
#endif
	const auto* data = F4SE::PluginVersionData::GetSingleton();
	a_info->infoVersion = F4SE::PluginInfo::kVersion;
	a_info->name = data ? data->GetPluginName().data() : "HighPolyDismembermentFix";
	a_info->version = data ? data->GetPluginVersion().pack() : 0;
	return data != nullptr;
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* a_f4se)
{
	if (!a_f4se || a_f4se->IsEditor())
		return false;
	const auto* profile = release::select(a_f4se->RuntimeVersion().pack());
#ifdef HPDF_EXPERIMENTAL
	const auto* ng = release::live(a_f4se->RuntimeVersion().pack());
	if (!release::accepts(a_f4se->RuntimeVersion().pack(), a_f4se->F4SEVersion().pack()))
		return false;
#else
	if (!profile || a_f4se->F4SEVersion().pack() < profile->minF4se)
		return false;
#endif
	F4SE::Init(a_f4se, { .trampoline = true, .trampolineSize = 128, .hook = false });
	try {
#ifdef HPDF_EXPERIMENTAL
		const auto settings = hpdf::StartRuntime(profile ? profile->name : ng->name);
#else
		const auto settings = hpdf::StartRuntime(profile->name);
#endif
		if (!settings.ready)
			return false;
		if (!settings.enabled) {
			hpdf::WriteLogLine("Disabled in configuration; zero hooks installed");
			return true;
		}
#ifdef HPDF_EXPERIMENTAL
		if (!profile)
			return hpdf::installLive(a_f4se, settings.verbose);
#endif
		if (!hpdf::install(a_f4se, *profile)) {
			hpdf::WriteLogLine("Correction disabled: startup validation or installation failed; native processing retained");
			return false;
		}
		return true;
	} catch (...) {
		hpdf::WriteLogLine("Startup exception; correction unavailable");
		return false;
	}
}
