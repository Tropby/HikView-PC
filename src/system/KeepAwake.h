#pragma once

// Keeps the screen on. Windows sees no input while somebody only watches.
class KeepAwake
{
public:
    ~KeepAwake() { set(false); }
    void set(bool on);
    bool isOn() const { return m_on; }

private:
    bool m_on = false;
};
