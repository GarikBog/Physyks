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

struct HoverCounter final : IClickableObject
{
    int hovered = 0;
    int exited = 0;
    int clicks = 0;
    int releases = 0;
    bool IsInClickBorder(sf::Vector2f pos) const override
    {
        return sf::FloatRect(1, 0, 10, 5).contains(pos);
    }
    void OnHover() override { ++hovered; }
    void OnUnhover() override { ++exited; }
    void OnClick() override { ++clicks; }
    void OnPress() override {}
    void OnRelease() override { ++releases; }
};

int main()
{
    HoverCounter button;
    if (button.Click({0,0}) || button.Release({11,0})) return 8;
    if (button.clicks || button.releases) return 9;
    if (!button.Click({1,0}) || !button.Release({10,4})) return 10;
    if (button.clicks != 1 || button.releases != 1) return 11;
    button.Hover({0,0});
    if (button.exited != 0) return 5;
    if (!button.Hover({1,0}) || !button.Hover({3,2})) return 12;
    if (button.hovered != 1 || button.exited != 0) return 13;
    button.Hover({0,0});
    button.Hover({0,0});
    if (button.hovered != 1 || button.exited != 1) return 6;
    button.Hover({1,0});
    button.Hover({0,0});
    if (button.hovered != 2 || button.exited != 2) return 7;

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
