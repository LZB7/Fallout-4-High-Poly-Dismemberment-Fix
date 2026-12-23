// Verifies the shared interception table against privately supplied clean EXEs
// and their Address Library bins. Portable C++: never executes game code.
// Usage: SiteTests <163|221|240> <Fallout4.exe> <version-x-y-z-0.bin> [...]
#include "../src/Sites.h"
#ifdef HPDF_EXPERIMENTAL
#	include "../src/NgLive.h"
#endif
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

using namespace hpdf::sites;
unsigned checks{};
#define CHECK(x)                                                         \
	do {                                                                 \
		++checks;                                                        \
		if (!(x)) {                                                      \
			std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); \
			std::exit(1);                                                \
		}                                                                \
	} while (0)

template <class T>
T get(const std::vector<std::uint8_t>& d, std::size_t o)
{
	T v{};
	CHECK(o + sizeof(T) <= d.size());
	std::memcpy(&v, d.data() + o, sizeof(T));
	return v;
}

std::vector<std::uint8_t> load(const char* path)
{
	std::ifstream f(path, std::ios::binary);
	CHECK(f.good());
	return { std::istreambuf_iterator<char>(f), {} };
}

// Section-mapped image at preferred base 0x140000000 (no relocation needed for reads).
struct Image
{
	std::vector<std::uint8_t>       bytes;
	static constexpr std::uintptr_t base = 0x140000000;
	bool                            read(std::uintptr_t address, void* out, std::size_t size) const
	{
		if (address < base || address - base > bytes.size() || bytes.size() - (address - base) < size)
			return false;
		std::memcpy(out, bytes.data() + (address - base), size);
		return true;
	}
};

Image map(const std::vector<std::uint8_t>& raw)
{
	const auto pe = get<std::uint32_t>(raw, 0x3C);
	CHECK(get<std::uint32_t>(raw, pe) == 0x4550 && get<std::uint16_t>(raw, pe + 4) == 0x8664);
	const auto sections = get<std::uint16_t>(raw, pe + 6), optional = get<std::uint16_t>(raw, pe + 20);
	CHECK(get<std::uint64_t>(raw, pe + 24 + 24) == Image::base);
	Image      image{ std::vector<std::uint8_t>(get<std::uint32_t>(raw, pe + 24 + 56)) };
	const auto headers = get<std::uint32_t>(raw, pe + 24 + 60);
	std::memcpy(image.bytes.data(), raw.data(), headers);
	for (unsigned i = 0; i < sections; ++i) {
		const auto s = pe + 24 + optional + 40 * i;
		const auto vsize = get<std::uint32_t>(raw, s + 8), va = get<std::uint32_t>(raw, s + 12);
		const auto rsize = get<std::uint32_t>(raw, s + 16), ro = get<std::uint32_t>(raw, s + 20);
		const auto n = std::min(rsize, vsize ? vsize : rsize);
		CHECK(std::size_t(va) + n <= image.bytes.size() && std::size_t(ro) + n <= raw.size());
		std::memcpy(image.bytes.data() + va, raw.data() + ro, n);
	}
	return image;
}

std::uintptr_t resolve(const std::vector<std::uint8_t>& bin, std::uint64_t id)
{
	const auto count = get<std::uint64_t>(bin, 0);
	CHECK(8 + count * 16 <= bin.size());
	std::size_t lo = 0, hi = count;
	while (lo < hi) {
		const auto mid = (lo + hi) / 2;
		const auto key = get<std::uint64_t>(bin, 8 + mid * 16);
		if (key == id)
			return Image::base + get<std::uint64_t>(bin, 16 + mid * 16);
		key < id ? lo = mid + 1 : hi = mid;
	}
	return 0;
}

int main(int argc, char** argv)
{
	CHECK(argc >= 4 && (argc - 1) % 3 == 0);
	// Pattern parser sanity.
	CHECK(parse("48 8B ?? C3").valid && parse("48 8B ?? C3").size == 4 && parse("48 8B ?? C3").bytes[2] == -1);
	CHECK(!parse("4").valid && !parse("ZZ").valid && !parse("").valid);
	for (int arg = 1; arg < argc; arg += 3) {
		const std::string kind = argv[arg];
		CHECK(kind == "163" || kind == "221" || kind == "240");
		const auto  layout = kind == "163" ? Layout::OG : Layout::NGAE;
		const auto  other = kind == "163" ? Layout::NGAE : Layout::OG;
		const auto& profile = kind == "163" ? release::profile163 : kind == "221" ? release::profile221 :
		                                                                            release::profile240;
		auto        raw = load(argv[arg + 1]);
		auto        image = kind == "163" && raw.size() == profile.imageSize ? Image{ std::move(raw) } : map(raw);
		const auto  bin = load(argv[arg + 2]);
		Addresses   a{};
		for (unsigned f = 0; f < FieldCount; ++f) {
			a[f] = resolve(bin, ids[static_cast<unsigned>(layout)][f]);
			CHECK(a[f] != 0);
		}
		std::ifstream file(argv[arg + 2], std::ios::binary);
		Addresses     live{};
		CHECK(readIds(file, bin.size(), layout, Image::base, live) && live == a);
		file.seekg(0);
		CHECK(!readIds(file, bin.size() - 1, layout, Image::base, live));
		auto        reader = [&](std::uintptr_t p, void* out, std::size_t n) { return image.read(p, out, n); };
		const char* failure = verifyProfile(profile, Image::base, a, reader);
		if (failure)
			std::fprintf(stderr, "%s: %s\n", argv[arg + 1], failure);
		CHECK(failure == nullptr);

#ifdef HPDF_EXPERIMENTAL
		// Exercise the NG admission algorithm on two differently located AE
		// controls. These are not NG binaries and do not prove NG compatibility.
		if (kind != "163") {
			namespace ng = hpdf::ng;
			const auto runtime = kind == "221" ? 0x010a3d40u : 0x010a3d80u;
			const auto minimum = kind == "221" ? 0x70010u : 0x70020u;
			CHECK(release::accepts(runtime, minimum));
			CHECK(!release::accepts(runtime, minimum - 1));
			CHECK(!release::select(runtime));
			ng::Table db;
			file.clear();
			file.seekg(0);
			CHECK(db.load(file, bin.size()));
			Addresses   derived{};
			std::string last;
			auto        validateLive = [&] {
                derived = {};
                return ng::validate(db, Image::base, reader, [&](const char* msg) { last = msg; }, true, derived);
			};
			if (!validateLive()) {
				std::fprintf(stderr, "%s\n", last.c_str());
				CHECK(false);
			}
			CHECK(derived == a);
			auto rejectAt = [&](unsigned rva) {
				image.bytes[rva] ^= 1;
				CHECK(!validateLive() && derived == Addresses{});
				image.bytes[rva] ^= 1;
			};
			rejectAt(0);
			for (const auto& w : ng::windows) {
				auto rva = db.find(w.id, static_cast<unsigned>(image.bytes.size()));
				rejectAt(rva);
				for (unsigned i = 0; i < w.count; ++i) rejectAt(rva + ng::operands[w.first + i].offset);
			}
			auto                         owner = a[DoCut] - Image::base;
			auto                         saved = image.bytes[owner];
			std::array<unsigned char, 5> old{};
			std::memcpy(old.data(), image.bytes.data() + owner, 5);
			auto disp = static_cast<std::int32_t>(a[PerShape] - a[DoCut] - 5);
			image.bytes[owner] = 0xe8;
			std::memcpy(image.bytes.data() + owner + 1, &disp, 4);
			CHECK(!validateLive() && last.find("ambiguous") != std::string::npos);
			std::memcpy(image.bytes.data() + owner, old.data(), 5);
			CHECK(image.bytes[owner] == saved && validateLive());
			const auto first = db.rows.front();
			db.rows.front().id = db.rows[1].id;
			std::string invalid(reinterpret_cast<const char*>(bin.data()), bin.size());
			std::memcpy(invalid.data() + 8, &db.rows.front(), sizeof(first));
			std::istringstream duplicate(invalid);
			CHECK(!db.load(duplicate, bin.size()));
			std::istringstream shortFile(invalid.substr(0, 24));
			CHECK(!db.load(shortFile, bin.size()));
			db.rows.clear();
			CHECK(!validateLive() && derived == Addresses{});
			std::printf("PASS NG %X policy on AE %s control, including ambiguous and altered sites\n", runtime, kind.c_str());
		}
#endif
		// The other layout's offsets must not validate against this build.
		Addresses wrong{};
		for (unsigned f = 0; f < FieldCount; ++f) wrong[f] = resolve(bin, ids[static_cast<unsigned>(other)][f]);
		bool anyResolved = false;
		for (auto v : wrong) anyResolved |= v != 0;
		if (anyResolved)
			CHECK(verify(other, wrong, reader) != nullptr);

		// Every hook site, layout constant and RIP global must be load-bearing.
		const auto h = hooks(layout, a);
		auto       mutate = [&](std::uintptr_t address, const char* label) {
            auto& byte = image.bytes[address - Image::base];
            byte ^= 0x01;
            const char* r = verifyProfile(profile, Image::base, a, reader);
            byte ^= 0x01;
            if (!r)
                std::fprintf(stderr, "mutation not detected: %s\n", label);
            CHECK(r != nullptr);
		};
		for (unsigned j = 0; j < profile.count; ++j) mutate(Image::base + profile.contracts[j].rva, profile.contracts[j].name);
		CHECK(verifyProfile(kind == "240" ? release::profile221 : release::profile240, Image::base, a, reader));
		mutate(h.shapeSite, "shape opcode");
		mutate(h.shapeSite + 1, "shape rel32");
		mutate(h.uploadSite, "upload opcode");
		mutate(h.uploadSite + 2, "upload rel32");
		mutate(h.tailSite, "tail opcode");
		mutate(h.tailSite + 4, "tail rel32");
		mutate(h.callerReturn - 1, "technique vcall slot");
		mutate(h.uploadSite - 4, "payload size");
		mutate(a[SegmentGetter] + 3, "segment getter offset");
		mutate(a[StartGetter] + 0x20, "start getter body");
		mutate(a[CountGetter] + 0x20, "count getter body");
		mutate(a[TechniqueRun] + 1, "technique prologue");
		// Patched instructions (as after a hook install) are rejected.
		auto& op = image.bytes[h.tailSite - Image::base];
		op = 0xE8;
		CHECK(verifyProfile(profile, Image::base, a, reader) != nullptr);
		op = 0xE9;
		CHECK(verifyProfile(profile, Image::base, a, reader) == nullptr);
		// A missing ID fails closed.
		auto missing = a;
		missing[TlsIndex] = 0;
		CHECK(verify(layout, missing, reader) != nullptr);
		// A shifted global (e.g. a different build reusing an ID) fails closed.
		auto shifted = a;
		shifted[Renderer] += 8;
		CHECK(verify(layout, shifted, reader) != nullptr);
		shifted = a;
		shifted[TlsIndex] += 4;
		CHECK(verify(layout, shifted, reader) != nullptr);
		std::printf("PASS %s %s: shape %llx upload %llx tail %llx return %llx\n", kind.c_str(), argv[arg + 1],
			(unsigned long long)h.shapeSite, (unsigned long long)h.uploadSite, (unsigned long long)h.tailSite, (unsigned long long)h.callerReturn);
	}
	std::printf("PASS %u checks\n", checks);
}
