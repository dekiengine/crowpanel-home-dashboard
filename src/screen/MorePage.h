#pragma once

// The page "More": puts its cards where there is room for them, hides those
// the home has nothing for, and paints their faces into the page's backdrop.
// One solid picture for all of it: drawn as sprites of their own, the cards'
// see-through glass would be blended every frame.

#include "common/Parts.h"
#include "common/Settle.h"
#include "common/Style.h"
#include "ha/Cards.h"

#include <memory>
#include <vector>

namespace Home
{

class MorePage
{
public:
    void Wire(const Parts& parts, const HomeSetup& setup);
    void Update(float seconds);
    // The cards settle into place (Settle.h), as the page is shown: from
    // below with 1, from above with -1.
    void SettleIn(int from);

    // What is behind the cards and where its left top corner is on the screen,
    // for a picture that has to look as if its corners were round.
    struct Behind
    {
        const Deki2D::Sprite* picture = nullptr;
        int x = 0;
        int y = 0;
    };
    Behind Backdrop() const;

private:
    void Paint(const std::vector<CardBox>& cards);
    static void MoveBy(Deki::Object* o, int right, int down);

    // A card's parts, where they belong, and its turn as the cards settle
    struct Group
    {
        Deki::Object* parts = nullptr;
        float x = 0.0f;
        float y = 0.0f;
        int turn = 0;
    };
    void PutGroups();

    std::vector<Group> m_Groups;
    // Large cards with much on them: one at a time
    Settle m_Settle{ 0.06f, 0.055f };
    Deki2D::SpriteComponent* m_Back = nullptr;
    std::unique_ptr<Deki2D::Sprite> m_Painted;
};

}
