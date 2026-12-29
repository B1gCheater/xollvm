#include "llvm/Transforms/Obfuscator/ADec/ArchBackend.h"

#include <cstdint>
#include <string>

using namespace llvm;
using namespace llvm::obf::adec;

namespace {

// Append a 32-bit word as "0xNNNNNNNN" for generated .4byte directives.
static void appendHexWord(std::string& Out, uint32_t W) {
	static const char Hex[] = "0123456789abcdef";
	Out += "0x";
	for (int Shift = 28; Shift >= 0; Shift -= 4)
		Out.push_back(Hex[(W >> Shift) & 0x0f]);
}

// AArch64 anti-disassembly gadgets are generated per function/seed.
//
// AArch64 uses fixed 4-byte instructions, so overlapping isn't possible.
// Each gadget is a branch ("b 1f") over one or two 32-bit data words that
// decode as valid but misleading instructions when scanned linearly. The
// branch always skips the data at runtime.
class AArch64Backend final : public ADecArchBackend {
public:
	llvm::StringRef archName() const override { return "aarch64"; }

	bool matches(const llvm::Triple& T) const override {
		return T.isAArch64();
	}

	void generateBuiltinGadgets(
	    llvm::obf::Rng& R, llvm::StringSaver& Saver,
	    llvm::SmallVectorImpl<GadgetSpec>& Out) const override {
		const unsigned Count = 12u + R.range(13u); // 12..24 gadgets
		for (unsigned I = 0; I < Count; ++I) {
			const unsigned Words = 1u + R.range(2u); // 1..2 words

			std::string Body = "b 1f\n";
			for (unsigned J = 0; J < Words; ++J) {
				uint32_t W = R.u32();
				if (W == 0)
					W = R.u32() | 1u;
				Body += ".4byte ";
				appendHexWord(Body, W);
				Body.push_back('\n');
			}
			Body += "1:";

			GadgetSpec G;
			G.Name = Saver.save("a64.dyn." + std::to_string(I));
			G.Arch = Saver.save(archName());
			G.Category = Saver.save("anti-disasm");
			G.Weight = 1;
			G.Body = Saver.save(Body);
			Out.push_back(G);
		}
	}

	llvm::StringRef defaultClobbers() const override { return ""; }
};

} // namespace

namespace llvm {
namespace obf {
namespace adec {

std::unique_ptr<ADecArchBackend> makeAArch64Backend() {
	return std::make_unique<AArch64Backend>();
}

} // namespace adec
} // namespace obf
} // namespace llvm
