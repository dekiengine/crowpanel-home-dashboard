#pragma once

// Memory for the painted pieces of the ceramic, all from one large block of the
// board's external memory. They come and go all day, of every size: among the
// rest of the memory they leave it full of holes, none of them large enough for
// a camera's picture.

#include <cstddef>
#include <cstdint>

namespace Home
{

class PieceRoom
{
public:
    PieceRoom() = default;
    ~PieceRoom();
    PieceRoom(const PieceRoom&) = delete;
    PieceRoom& operator=(const PieceRoom&) = delete;

    // False where the block has no room for it.
    bool Allocate(size_t bytes);
    uint8_t* Data() const { return m_Data; }
    size_t Count() const { return m_Bytes; }

private:
    uint8_t* m_Data = nullptr;
    size_t m_Bytes = 0;
};

}  // namespace Home
