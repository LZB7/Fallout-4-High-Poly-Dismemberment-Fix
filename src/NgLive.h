#pragma once
#include "Sites.h"
#include <algorithm>
#include <cstdio>
#include <vector>

// NG only. No pointer is used to patch code until every check below and
// the shared ABI checks succeed. See docs/NG.md for provenance and limits.
namespace hpdf::ng
{
	using namespace sites;
	struct Operand
	{
		unsigned offset, end, id;
	};
	struct Window
	{
		unsigned      id, size, first, count;
		std::uint64_t hash;
		const char*   name;
	};
#include "NgContracts.inc"

	struct Row
	{
		std::uint64_t id, rva;
	};
	static_assert(sizeof(Row) == 16);
	struct Table
	{
		std::vector<Row> rows;
		bool             load(std::istream& input, std::streamoff length)
		{
			std::uint64_t n{};
			if (!input.read(reinterpret_cast<char*>(&n), 8) || !n || n > 4000000 ||
				length != static_cast<std::streamoff>(8 + 16 * n))
				return false;
			rows.resize(static_cast<std::size_t>(n));
			if (!input.read(reinterpret_cast<char*>(rows.data()), length - 8))
				return false;
			for (std::size_t i = 1; i < rows.size(); ++i)
				if (rows[i - 1].id >= rows[i].id)
					return false;
			return true;
		}
		std::uint32_t find(unsigned id, std::uint32_t size) const
		{
			auto it = std::lower_bound(rows.begin(), rows.end(), id, [](const Row& row, unsigned key) { return row.id < key; });
			if (it == rows.end() || it->id != id || it->rva >= size)
				return 0;
			return static_cast<std::uint32_t>(it->rva);
		}
	};

	// A candidate must be unique in its reviewed owner. The normalized code
	// fingerprint then proves the expected instruction boundaries and flow.
	// An apparent second hit even inside an operand is conservatively rejected.
	inline unsigned candidates(const std::uint8_t* code, unsigned size, unsigned owner,
		unsigned target, std::uint8_t op, unsigned& offset)
	{
		unsigned count = 0;
		for (unsigned j = 0; j + 5 <= size; ++j) {
			if (code[j] != op)
				continue;
			std::int32_t delta{};
			std::memcpy(&delta, code + j + 1, 4);
			if (std::int64_t(owner) + j + 5 + delta == target) {
				offset = j;
				++count;
			}
		}
		return count;
	}

	template <class Read, class Log>
	bool validate(const Table& db, std::uintptr_t base, Read read, Log log, bool verbose, Addresses& out)
	{
		char line[240]{};
		auto fail = [&](const char* why, unsigned id = 0, unsigned offset = 0) {
			std::snprintf(line, sizeof(line), "NG declined: %s (ID %u, offset +%X); zero hooks", why, id, offset);
			log(line);
			return false;
		};
		std::uint32_t pe{}, sig{}, size{};
		std::uint16_t mz{}, machine{}, magic{}, sections{}, optional{};
		if (!base || base > UINTPTR_MAX - 0x80000000ull || !read(base, &mz, 2) || mz != 0x5a4d ||
			!read(base + 60, &pe, 4) || pe > 4096 || !read(base + pe, &sig, 4) || sig != 0x4550 ||
			!read(base + pe + 4, &machine, 2) || machine != 0x8664 || !read(base + pe + 6, &sections, 2) ||
			!sections || sections > 96 || !read(base + pe + 20, &optional, 2) || optional != 240 ||
			!read(base + pe + 24, &magic, 2) || magic != 0x20b || !read(base + pe + 80, &size, 4) ||
			size < 65536 || size > 0x7fffffffu)
			return fail("invalid x64 module");
		auto codeRange = [&](unsigned r, unsigned n) {
			for (unsigned i = 0; i < sections; ++i) {
				auto          entry = base + pe + 24 + optional + 40 * i;
				std::uint32_t start{}, length{}, flags{};
				if (!read(entry + 8, &length, 4) || !read(entry + 12, &start, 4) || !read(entry + 36, &flags, 4))
					return false;
				if ((flags & 0x20000000u) && start < size && length <= size - start && r >= start &&
					n <= length && r - start <= length - n)
					return true;
			}
			return false;
		};
		Addresses a{};
		for (unsigned f = 0; f < FieldCount; ++f) {
			const auto id = static_cast<unsigned>(ids[1][f]);
			auto       r = db.find(id, size);
			if (!r)
				return fail("unresolved anchor", id);
			if (f != Renderer && f != TlsIndex && !codeRange(r, 0x80))
				return fail("non-code anchor", id);
			a[f] = base + r;
			if (verbose) {
				std::snprintf(line, sizeof(line), "NG ID %u RVA %X", id, r);
				log(line);
			}
		}
		std::array<std::uint8_t, 4096> bytes{};
		const auto                     h = hooks(Layout::NGAE, a);
		for (const auto& w : windows) {
			const auto r = db.find(w.id, size);
			if (!r || w.size > bytes.size() || !codeRange(r, w.size) || !read(base + r, bytes.data(), w.size))
				return fail("missing or unreadable code window", w.id);
			if (base + r == a[DoCut] || base + r == a[PerShape] || base + r == a[TechniqueRun]) {
				bool     shape = base + r == a[DoCut], tail = base + r == a[TechniqueRun];
				auto     site = shape ? h.shapeSite : tail ? h.tailSite :
				                                             h.uploadSite;
				auto     target = a[shape ? PerShape : tail ? RunComputeShader :
															  SetComputeConstants];
				unsigned offset{};
				auto     count = candidates(bytes.data(), w.size, r, static_cast<unsigned>(target - base), tail ? 0xe9 : 0xe8, offset);
				if (count != 1)
					return fail(count ? "ambiguous branch" : "target branch absent", w.id);
				if (base + r + offset != site)
					return fail("branch context moved", w.id, offset);
				if (verbose) {
					std::snprintf(line, sizeof(line), "NG branch ID %u +%X RVA %X -> %X", w.id, offset, r + offset, static_cast<unsigned>(target - base));
					log(line);
				}
			}
			// Only erase a displacement after independently checking its exact target.
			// No wildcard opcodes, register operands, field offsets or local branches.
			for (unsigned j = 0; j < w.count; ++j) {
				const auto&  ref = operands[w.first + j];
				const auto   target = db.find(ref.id, size);
				std::int32_t delta{};
				std::memcpy(&delta, bytes.data() + ref.offset, 4);
				if (!target || std::int64_t(r) + ref.end + delta != target) {
					if (verbose) {
						std::snprintf(line, sizeof(line), "NG %s expects target ID %u RVA %X, actual %llX", w.name, ref.id, target,
							static_cast<unsigned long long>(std::int64_t(r) + ref.end + delta));
						log(line);
					}
					return fail(target ? "relative target mismatch" : "unresolved operand ID", w.id, ref.offset);
				}
				std::memset(bytes.data() + ref.offset, 0, 4);
			}
			const auto hash = fnv1a(bytes.data(), w.size);
			if (verbose || hash != w.hash) {
				std::snprintf(line, sizeof(line), "NG %s RVA %X signature %016llX expected %016llX", w.name, r,
					static_cast<unsigned long long>(hash), static_cast<unsigned long long>(w.hash));
				log(line);
			}
			if (hash != w.hash)
				return fail("instruction fingerprint mismatch", w.id);
		}
		if (auto error = verify(Layout::NGAE, a, read))
			return fail(error);
		out = a;
		return true;
	}
}
