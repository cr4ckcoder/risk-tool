#pragma once
#include <vector>
#include <memory>
#include <iostream>
#include "metrics/IMetric.h"
#include "metrics/MetricCalculators.h"

class MetricEngine {
    std::vector<std::shared_ptr<IMetric>> m_metrics;

public:
    MetricEngine() {
        // Register all metrics
        m_metrics.push_back(std::make_shared<ExposureMetric>());
        m_metrics.push_back(std::make_shared<PnLMetric>());
        m_metrics.push_back(std::make_shared<VolatilityMetric>());
        m_metrics.push_back(std::make_shared<MarginUsageMetric>());
        m_metrics.push_back(std::make_shared<DrawdownMetric>());
        m_metrics.push_back(std::make_shared<LeverageMetric>());
        m_metrics.push_back(std::make_shared<VaRMetric>());
        m_metrics.push_back(std::make_shared<SharpeRatioMetric>());
        m_metrics.push_back(std::make_shared<GreeksMetric>());
        m_metrics.push_back(std::make_shared<GreeksMetric>());
        m_metrics.push_back(std::make_shared<LiquidityMetric>());
    }

    void SetPublisher(PublisherCallback publisher) {
        for (auto& metric : m_metrics) {
            metric->SetPublisher(publisher);
        }
    }

    void Process(const std::string& topic, const json& payload) {
        // In a real system, we might route specific topics to specific metrics.
        // For now, we broadcast to all or log.
        
        std::cout << "[Engine] Processing " << topic << std::endl;

        for (auto& metric : m_metrics) {
            try {
                metric->Calculate(payload);
            } catch (const std::exception& e) {
                std::cerr << "Error calculating " << metric->GetName() << ": " << e.what() << std::endl;
            }
        }
        // std::cout << "[Engine] Completed processing " << topic << std::endl;
        if (topic != "tick") { // Reduce noise from ticks
             std::cout << "[Engine] Processed " << topic << std::endl;
        }
    }
};
