#pragma once

// While the panel is changed, each pencil grows a little and back, slowly, so
// the pencils are easy to find. All of them in step. A deki-tween
// TweenComponent on the pencil scales it; it is added the first time.

namespace Deki
{
class Object;
}

namespace Home
{

// Bounces `pencil` when `on`, and puts it back to its size when not.
void Bounce(Deki::Object* pencil, bool on);

}
