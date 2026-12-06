#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace {

// The body of DEFINE_REX_FUNC(sub_8297CE78) in the checked-in generated code.
std::string ChildTableFunction() {
  for (const auto& entry : std::filesystem::directory_iterator(GTA4_GENERATED_DIR)) {
    const std::string name = entry.path().filename().string();
    if (!name.starts_with("gta4_recomp.") || entry.path().extension() != ".cpp") continue;
    std::ifstream file(entry.path(), std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    const size_t start = text.find("DEFINE_REX_FUNC(sub_8297CE78)");
    if (start == std::string::npos) continue;
    const size_t end = text.find("\nDEFINE_REX_FUNC(", start + 1);
    return text.substr(start, end == std::string::npos ? std::string::npos : end - start);
  }
  return {};
}

}  // namespace

// sub_8297CE78 loads children from object+48+648+i*4 (`addi r10,<i>,162`,
// `rlwinm`, `lwzx <child>,r10,r11`) and reads each child's words at +100 and
// +108. The table can hold freed objects or small integers: child=000000E2
// crashed a Retroid Pocket 5 (fault at guest 0x146, 2026-12-06) in a load
// that tools/apply_generated_patches.py did not guard.
TEST_CASE("GTA IV sub_8297CE78 guards every child-table load",
          "[gta4][stale_object]") {
  const std::string body = ChildTableFunction();
  REQUIRE_FALSE(body.empty());

  const std::regex load(
      R"(\t// addi r10,r\d+,162\n[^\n]*\n\t// rlwinm r10,r10,2,0,29\n[^\n]*\n)"
      R"(\t// lwzx (r\d+),r10,r11\n[^\n]*\n)");
  std::vector<std::string> unguarded;
  size_t loads = 0;
  for (auto it = std::sregex_iterator(body.begin(), body.end(), load); it != std::sregex_iterator();
       ++it) {
    ++loads;
    const std::string child = (*it)[1].str();
    const size_t after = it->position() + it->length();
    const size_t guard = body.find("GTA4_StaleChildGuard(" + child, after);
    const size_t endif = body.find("\n#endif\n", after);
    if (body.compare(after, 25, "#if defined(__ANDROID__)\n") != 0 ||
        guard == std::string::npos || guard > endif) {
      unguarded.push_back(child);
    }
  }
  CHECK(loads == 2);
  for (const auto& child : unguarded) UNSCOPED_INFO("unguarded child load into " << child);
  CHECK(unguarded.empty());
}
