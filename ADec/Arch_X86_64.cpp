#include "llvm/Transforms/Obfuscator/ADec/ArchBackend.h"

#include <cstdint>
#include <string>

using namespace llvm;
using namespace llvm::obf::adec;

namespace {

// Append a byte as "0xNN" so generated .byte directives stay pure hex.
static void appendHexByte(std::string& Out, uint8_t B) {
	static const char Hex[] = "0123456789abcdef";
	Out += "0x";
	Out.push_back(Hex[B >> 4]);
	Out.push_back(Hex[B & 0x0f]);
}

// x86_64 anti-disassembly gadgets are generated per function/seed.
//
// Every gadget starts with a short unconditional jmp (0xeb) whose rel8
// displacement skips exactly Len bytes of pseudo-instruction data. At
// runtime the CPU only executes the jmp, so control flow and register
// state are untouched. A linear-sweep disassembler instead decodes the
// skipped bytes (prefixes / random data), desyncing its instruction
// stream. The byte sequence is never a fixed dictionary.
class X86_64Backend final : public ADecArchBackend {
public:
	llvm::StringRef archName() const override { return "x86_64"; }

	bool matches(const llvm::Triple& T) const override {
		return T.isX86() && T.isArch64Bit();
	}

	void generateBuiltinGadgets(
	    llvm::obf::Rng& R, llvm::StringSaver& Saver,
	    llvm::SmallVectorImpl<GadgetSpec>& Out) const override {
		// Common x86 multi-byte / prefix bytes mixed with random bytes.
		static const uint8_t PseudoPrefixes[] = {
		    0x48, 0x49, 0x4c, // REX.W / REX.WB / REX.WR
		    0x66,             // operand-size prefix
		    0x0f,             // two-byte opcode escape
		    0xe8,             // CALL rel32
		    0xf0,             // LOCK prefix
		    0xf3,             // REP/REPNE prefix
		    0xc4,             // VEX 3-byte prefix
		    0x2e,             // CS segment override
		};

		const unsigned Count = 12u + R.range(13u); // 12..24 gadgets
		for (unsigned I = 0; I < Count; ++I) {
			// Short jmp displacements are rel8; keep within 1..8 so the
			// branch target is immediately after the skipped pseudo bytes.
			const unsigned Len = 1u + R.range(8u); // 1..8 bytes

			std::string Body = ".byte 0xeb,";
			appendHexByte(Body, (uint8_t)Len);
			for (unsigned J = 0; J < Len; ++J) {
				uint8_t B;
				if (R.range(2u) == 0)
					B = PseudoPrefixes[R.range(
					    (uint32_t)(sizeof(PseudoPrefixes) /
					               sizeof(PseudoPrefixes[0])))];
				else
					B = (uint8_t)R.range(256u);
				Body.push_back(',');
				appendHexByte(Body, B);
			}

			GadgetSpec G;
			G.Name = Saver.save("x86.dyn." + std::to_string(I));
			G.Arch = Saver.save(archName());
			G.Category = Saver.save("anti-disasm");
			G.Weight = 1;
			// Clobbers left empty: the pool supplies DefaultClobbers.
			G.Body = Saver.save(Body);
			Out.push_back(G);
		}
	}

	llvm::StringRef defaultClobbers() const override {
		return "~{dirflag},~{fpsr},~{flags}";
	}
};

} // namespace

namespace llvm {
namespace obf {
namespace adec {

std::unique_ptr<ADecArchBackend> makeX86_64Backend() {
	return std::make_unique<X86_64Backend>();
}

} // namespace adec
} // namespace obf
} // namespace llvm
