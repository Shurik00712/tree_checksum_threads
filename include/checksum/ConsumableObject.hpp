#pragma once

class ConsumableObject {
public:
    virtual ~ConsumableObject() = default;
    virtual bool process() = 0;
};
