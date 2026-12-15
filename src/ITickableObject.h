#ifndef I_TICKABLE_OBJECT
#define I_TICKABLE_OBJECT

class ITickableObject
{
public:
    ITickableObject();
    virtual ~ITickableObject();
    ITickableObject(const ITickableObject&) = delete;
    ITickableObject& operator=(const ITickableObject&) = delete;

    // Elapsed time in seconds since the previous tick.
    virtual void Tick(float TimeDelta) = 0;

protected:
    // Registration belongs to the object's address, not its movable state.
    ITickableObject(ITickableObject&&) : ITickableObject() {}
    ITickableObject& operator=(ITickableObject&&) noexcept { return *this; }
};

#endif // !I_TICKABLE_OBJECT
