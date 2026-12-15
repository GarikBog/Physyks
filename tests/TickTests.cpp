#include "Game.h"
#include "ITickableObject.h"

#include <memory>

struct Counter final : ITickableObject
{
    int calls = 0;
    float elapsed = 0;

    void Tick(float TimeDelta) override
    {
        ++calls;
        elapsed += TimeDelta;
    }
};

struct Replacer final : ITickableObject
{
    std::unique_ptr<Counter> target = std::make_unique<Counter>();

    void Tick(float) override
    {
        if (!replaced)
        {
            target = std::make_unique<Counter>();
            replaced = true;
        }
    }

    bool replaced = false;
};

int main()
{
    Counter first;
    {
        Replacer replacer;
        Counter last;
        Game::Tick(0.125f);
        if (first.calls != 1 || last.calls != 1 || replacer.target->calls != 0) return 1;
        if (first.elapsed != 0.125f || last.elapsed != first.elapsed) return 2;
        Game::Tick(0.25f);
        if (replacer.target->calls != 1 || replacer.target->elapsed != 0.25f) return 3;
    }
    Game::Tick(0.5f);
    return first.calls == 3 && first.elapsed == 0.875f ? 0 : 4;
}
