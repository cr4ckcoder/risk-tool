#pragma once
#include "json.hpp"
#include <string>

#include <functional>

using json = nlohmann::json;

// Callback for publishing messages: topic, payload
using PublisherCallback = std::function<void(const std::string&, const json&)>;

class IMetric {
public:
    virtual ~IMetric() = default;
    virtual std::string GetName() const = 0;
    virtual void Calculate(const json& data) = 0;
    
    virtual void SetPublisher(PublisherCallback publisher) {
        // Default implementation does nothing
    }
};
