#include "common/PieceRoom.h"

#include <deki/providers/Memory.h>

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#include <multi_heap.h>
#endif

namespace Home
{

#ifdef ESP_PLATFORM
namespace
{
// What the pieces and the tiles put together may take (CeramicComponent), and
// some for the holes among them
constexpr size_t kBlock = 4864 * 1024;

multi_heap_handle_t Block()
{
    static const multi_heap_handle_t s_Block = []() -> multi_heap_handle_t
    {
        void* memory = heap_caps_malloc(kBlock, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        return memory ? multi_heap_register(memory, kBlock) : nullptr;
    }();
    return s_Block;
}
}  // namespace

PieceRoom::~PieceRoom()
{
    if (m_Data)
    {
        multi_heap_free(Block(), m_Data);
    }
}

bool PieceRoom::Allocate(size_t bytes)
{
    if (m_Data || !Block())
    {
        return false;
    }
    m_Data = static_cast<uint8_t*>(multi_heap_malloc(Block(), bytes));
    m_Bytes = m_Data ? bytes : 0;
    return m_Data != nullptr;
}
#else
PieceRoom::~PieceRoom()
{
    if (m_Data)
    {
        Deki::Memory::Free(m_Data);
    }
}

bool PieceRoom::Allocate(size_t bytes)
{
    if (m_Data)
    {
        return false;
    }
    m_Data = static_cast<uint8_t*>(Deki::Memory::Allocate(bytes, Deki::Memory::External));
    m_Bytes = m_Data ? bytes : 0;
    return m_Data != nullptr;
}
#endif

}  // namespace Home
