// sub_8296E480(owner r3, out r4) copies the world matrix of the object at
// owner+56 into out, following object->[4]->[12] to a type check and a
// skeleton query; with no object it writes an identity matrix instead. The
// title frees such objects on another thread while this one still holds the
// owner, a race the console's timing hid: the faster renderer exposes it as
// a crash on an unmapped page inside this function. When the object's
// pointer chain no longer leads to mapped memory, take the title's own
// no-object path rather than fault.
#include <android/log.h>

#include <atomic>
#include <cstdint>
#include <string>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/diagnostics/policy.h>
#include <rex/logging.h>
#include <rex/runtime.h>

#include "gta4_init.h"

REXCVAR_DEFINE_BOOL(gta4_stale_object_guard, true, "GTA IV/Stability",
                    "Treat an object whose pointers lead to unmapped memory as absent in "
                    "sub_8296E480, sub_8296E310, sub_8297CE78, sub_82477E30 and sub_8296DA90 instead of "
                    "crashing");

namespace {

std::atomic<uint64_t> g_stale_objects{0};

// Recently confirmed accessible 4 KB pages, valid while their heap's access
// epoch is unchanged (it reads 0 during a mutation and moves after it).
struct AccessiblePage {
  const void* heap = nullptr;
  uint64_t epoch = 0;
  uint32_t page = UINT32_MAX;
  bool writable = false;
};
thread_local AccessiblePage t_pages[16];
thread_local uint32_t t_page_cursor = 0;

bool PageAccessible(rex::memory::Memory* memory, uint32_t address, bool write) {
  auto* heap = memory->LookupHeap(address);
  if (!heap) return false;
  const uint64_t epoch = heap->access_epoch();
  const uint32_t page = address >> 12;
  for (const AccessiblePage& cached : t_pages) {
    if (cached.page == page && cached.heap == heap && cached.epoch == epoch && epoch) {
      return !write || cached.writable;
    }
  }
  const uint32_t first = page << 12;
  using rex::memory::PageAccess;
  const auto access = heap->QueryRangeAccess(first, first + 0xFFF);
  const bool writable = access == PageAccess::kReadWrite || access == PageAccess::kExecuteReadWrite;
  const bool readable =
      writable || access == PageAccess::kReadOnly || access == PageAccess::kExecuteReadOnly;
  if (readable && epoch) t_pages[t_page_cursor++ % 16] = {heap, epoch, page, writable};
  return write ? writable : readable;
}

bool Accessible(uint32_t address, uint64_t bytes, bool write) {
  if (!address || !bytes || address + bytes > uint64_t(UINT32_MAX) + 1) return false;
  auto* runtime = rex::Runtime::instance();
  auto* memory = runtime ? runtime->memory() : nullptr;
  if (!memory) return false;
  const uint32_t end = uint32_t(address + bytes - 1);
  for (uint32_t page = address >> 12; page <= end >> 12; ++page) {
    if (!PageAccessible(memory, page == address >> 12 ? address : page << 12, write)) return false;
  }
  return true;
}

bool Readable(uint32_t address, uint64_t bytes) { return Accessible(address, bytes, false); }

// A live object is written to; a pointer into the title's read-only image
// (child=832FFF20 faulted on a store, 2026-12-06) is readable but not live.
bool Writable(uint32_t address, uint64_t bytes) { return Accessible(address, bytes, true); }

// The first few hits and every 1024th go to logcat and to the runtime log, which
// crash reports quote.
template <typename... Args>
void ReportStale(fmt::format_string<Args...> format, Args&&... args) {
  const uint64_t count = g_stale_objects.fetch_add(1, std::memory_order_relaxed) + 1;
  if (count > 8 && count % 1024) return;
  const std::string text = fmt::format(format, std::forward<Args>(args)...);
  if (rex::diagnostics::IsEnabled(rex::diagnostics::Category::kLogging)) {
    REXLOG_WARN("stale-object-guard: #{} {}", count, text);  // also reaches logcat
  } else {
    __android_log_print(ANDROID_LOG_WARN, "LibertyRecomp", "stale-object-guard: #%llu %s",
                        static_cast<unsigned long long>(count), text.c_str());
  }
}

}  // namespace

// Both copy routines share one layout: owner+object_offset -> object (matrix
// at +16, link at +4), link+12 -> typed object (type byte at +4), owner+
// table_offset read for the skeleton query. Returns false (after writing the
// title's no-object identity) when that chain no longer leads to mapped
// memory; true when the original should run.
static bool GuardedMatrixCopy(PPCContext& ctx, uint8_t* base, uint32_t object_offset,
                       uint32_t table_offset, const char* name) {
  if (!REXCVAR_GET(gta4_stale_object_guard)) return true;
  const uint32_t owner = ctx.r3.u32;
  const uint32_t out = ctx.r4.u32;
  bool valid = Readable(owner + object_offset, 4) && Readable(owner + table_offset, 4) &&
               Readable(out, 64);
  const uint32_t object = valid ? REX_LOAD_U32(owner + object_offset) : 0;
  if (valid && object) {
    valid = Readable(object, 80);
    const uint32_t link = valid ? REX_LOAD_U32(object + 4) : 0;
    valid = valid && Readable(link + 12, 4);
    const uint32_t typed = valid ? REX_LOAD_U32(link + 12) : 0;
    valid = valid && Readable(typed + 4, 1);
  }
  if (valid) return true;
  ReportStale("{} owner={:08X} object={:08X} out={:08X}", name, owner, object, out);
  if (Readable(out, 64)) {
    // The title's no-object path: identity rotation, zero translation, with
    // its 1.0/0.0 constants read from the same addresses (lis -32256).
    const uint32_t one = REX_LOAD_U32(0x82000000u + 3400);
    const uint32_t zero = REX_LOAD_U32(0x82000000u + 2612);
    const uint32_t layout[9][2] = {{0, one},  {4, zero},  {8, zero},  {16, zero}, {20, one},
                                   {24, zero}, {32, zero}, {36, zero}, {40, one}};
    for (const auto& [offset, bits] : layout) REX_STORE_U32(out + offset, bits);
    for (uint32_t offset = 48; offset < 64; offset += 4) REX_STORE_U32(out + offset, 0);
  }
  return false;
}

// sub_8297CE78 walks an object's child table (object+48+648+i*4) and reads the
// child's words at +100 and +108 straight away: the same freed-object race, a
// crash with the game standing still (2026-10-09). The function loads a child
// from the table in two loops, and tools/apply_generated_patches.py (see its
// CHILD_LOADS) guards both: a child that no longer leads to mapped memory
// takes the title's empty-table path (r24 loop) or becomes null for the
// title's own null check (r27 loop; child=000000E2 crashed a Retroid Pocket
// 5 there, 2026-12-06).
extern "C" bool GTA4_StaleChildGuard(uint32_t child) {
  if (!REXCVAR_GET(gta4_stale_object_guard) || Writable(child + 100, 12)) return true;
  ReportStale("sub_8297CE78 child={:08X}", child);
  return false;
}

extern "C" void sub_8296E480(PPCContext& ctx, uint8_t* base) {
  if (GuardedMatrixCopy(ctx, base, 56, 112, "sub_8296E480")) __imp__sub_8296E480(ctx, base);
}

// Same routine for the object at owner+52 (table at owner+104).
extern "C" void sub_8296E310(PPCContext& ctx, uint8_t* base) {
  if (GuardedMatrixCopy(ctx, base, 52, 104, "sub_8296E310")) __imp__sub_8296E310(ctx, base);
}

// sub_82477EF0 walks the title's global entity list every frame and calls
// sub_82477E30 for each entity's children (entity+652+i*4), the table
// sub_8297CE78 reads. A collision left small integers in it (child=00000B32,
// then 00000002, 2026-10-10): sub_8297CE78's guard took its empty path, and
// sub_82477E30 then faulted reading the child's +52. A child that does not
// lead to mapped memory is skipped; the next frame walks the table again.
extern "C" void sub_82477E30(PPCContext& ctx, uint8_t* base) {
  const uint32_t child = ctx.r3.u32;
  if (!REXCVAR_GET(gta4_stale_object_guard) || Readable(child + 52, 8)) {
    __imp__sub_82477E30(ctx, base);
    return;
  }
  ReportStale("sub_82477E30 child={:08X}", child);
}

// sub_8296DA90(pool r3, owner r4) returns the owner's children (owner+48+648+
// i*4, count at owner+48+124: the table sub_8297CE78 walks) to the pool as
// child-48, and sub_82952FD8 later hands slot+48 to sub_8296DB98, which writes
// up to +1188. A null child became slot FFFFFFD0, and the next allocation
// faulted at guest 000004A0 (2026-12-06). A child that is not writable memory
// is dropped from the table instead, and the caller (lr) is reported to find
// what writes such entries.
extern "C" void sub_8296DA90(PPCContext& ctx, uint8_t* base) {
  if (REXCVAR_GET(gta4_stale_object_guard)) {
    const uint32_t owner = ctx.r4.u32 + 48;
    if (Readable(owner + 124, 4)) {
      const uint32_t count = REX_LOAD_U32(owner + 124);
      const uint32_t table = owner + 648;
      if (int32_t(count) > 0 && Writable(table, uint64_t(count) * 4)) {
        uint32_t kept = 0;
        for (uint32_t i = 0; i < count; ++i) {
          const uint32_t child = REX_LOAD_U32(table + i * 4);
          if (Writable(child, 1192)) {
            REX_STORE_U32(table + kept++ * 4, child);
          } else {
            ReportStale("sub_8296DA90 owner={:08X} child[{}/{}]={:08X} caller={:08X}", ctx.r4.u32,
                        i, count, child, uint32_t(ctx.lr));
          }
        }
        if (kept != count) REX_STORE_U32(owner + 124, kept);
        // With no children left the original would return the owner itself;
        // with children it returns only them and then clears the count.
        if (!kept) return;
      }
    }
  }
  __imp__sub_8296DA90(ctx, base);
}
