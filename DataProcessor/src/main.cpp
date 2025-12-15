#include <iostream>
#include <string>
#include <vector>
#include <csignal>
#include <atomic>
#include <thread>
#include <chrono>

#include "json.hpp"
#include <librdkafka/rdkafkacpp.h>
#include "MetricEngine.h"
#include "PersistenceManager.h"

using json = nlohmann::json;

std::atomic<bool> run(true);

void signal_handler(int) {
    run = false;
}

class KafkaConsumer {
    std::unique_ptr<RdKafka::KafkaConsumer> consumer;
    std::string errstr;

public:
    KafkaConsumer(const std::string& brokers, const std::string& group_id, const std::vector<std::string>& topics) {
        RdKafka::Conf *conf = RdKafka::Conf::create(RdKafka::Conf::CONF_GLOBAL);
        
        if (conf->set("bootstrap.servers", brokers, errstr) != RdKafka::Conf::CONF_OK) {
             std::cerr << "RdKafka conf set failed: " << errstr << std::endl;
             exit(1);
        }
        if (conf->set("group.id", group_id, errstr) != RdKafka::Conf::CONF_OK) {
             std::cerr << "RdKafka conf set group.id failed: " << errstr << std::endl;
             exit(1);
        }
        // Auto offset reset to earliest to ensure we see all data during development
        if (conf->set("auto.offset.reset", "earliest", errstr) != RdKafka::Conf::CONF_OK) {
             std::cerr << "RdKafka conf set auto.offset.reset failed: " << errstr << std::endl;
        }

        consumer.reset(RdKafka::KafkaConsumer::create(conf, errstr));
        if (!consumer) {
             std::cerr << "Failed to create consumer: " << errstr << std::endl;
             exit(1);
        }
        delete conf;

        RdKafka::ErrorCode resp = consumer->subscribe(topics);
        if (resp != RdKafka::ERR_NO_ERROR) {
            std::cerr << "Failed to subscribe: " << RdKafka::err2str(resp) << std::endl;
            exit(1);
        }
    }

    RdKafka::Message* consume() {
        return consumer->consume(1000); // 1000ms timeout
    }

    void close() {
        consumer->close();
    }
};

class KafkaProducer {
    std::unique_ptr<RdKafka::Producer> producer;
    std::string errstr;

public:
    KafkaProducer(const std::string& brokers) {
        RdKafka::Conf *conf = RdKafka::Conf::create(RdKafka::Conf::CONF_GLOBAL);
        
        if (conf->set("bootstrap.servers", brokers, errstr) != RdKafka::Conf::CONF_OK) {
            std::cerr << "RdKafka conf set failed: " << errstr << std::endl;
            exit(1);
        }

        producer.reset(RdKafka::Producer::create(conf, errstr));
        if (!producer) {
             std::cerr << "Failed to create producer: " << errstr << std::endl;
             exit(1);
        }
        delete conf;
    }

    void publish(const std::string& topic_name, const std::string& message) {
        if (message.empty()) return;

        RdKafka::ErrorCode resp = producer->produce(
            topic_name,
            RdKafka::Topic::PARTITION_UA,
            RdKafka::Producer::RK_MSG_COPY,
            const_cast<char *>(message.c_str()), message.size(),
            NULL, 0,
            0,
            NULL,
            NULL
        );

        if (resp != RdKafka::ERR_NO_ERROR) {
             std::cerr << "% Produce failed: " << RdKafka::err2str(resp) << std::endl;
        } else {
             producer->poll(0);
        }
    }

    void flush() {
        if(producer) producer->flush(1000);
    }
};

int main() {
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    std::string brokers = "localhost:9092";
    std::string group_id = "risk_processor_debug_v2";
    std::vector<std::string> topics = {"tick", "user", "order", "deal", "position", "config"};

    std::cout << "Starting Data Processor..." << std::endl;
    std::cout << "Brokers: " << brokers << std::endl;

    // Database Connection
    // running in docker, using localhost port 5432 exposed
    std::string dbConn = "postgresql://postgres:password@localhost:5432/risk_db";
    PersistenceManager db(dbConn);

    KafkaConsumer kafkaConsumer(brokers, group_id, topics);
    
    // Producer for calculated metrics (e.g. streaming PnL back to UI)
    KafkaProducer kafkaProducer(brokers);

    MetricEngine engine;
    
    // Wire up publisher
    engine.SetPublisher([&](const std::string& topic, const json& payload) {
        // We broadcast updates back to Kafka. 
        // For UserUpdates, we want to start sending them to "user" topic so Dashboard picks them up.
        // The topic argument here is the *source* topic usually, so we might need to be explicit.
        // Actually, let's just use the topic passed by the metric.
        kafkaProducer.publish(topic, payload.dump());
    });

    std::cout << "Listening for messages..." << std::endl;

    while (run) {
        std::unique_ptr<RdKafka::Message> msg(kafkaConsumer.consume());
        
        switch (msg->err()) {
            case RdKafka::ERR__TIMED_OUT:
                break;
            case RdKafka::ERR_NO_ERROR: {
                if (msg->len() > 0) {
                     std::string topic = msg->topic_name();
                     std::string payload(static_cast<const char *>(msg->payload()), msg->len());
                     
                     try {
                        json j = json::parse(payload);
                        
                        // 1. Calculate Metrics
                        engine.Process(topic, j);
                        
                        // 2. Persist to DB
                        db.Persist(topic, j);

                     } catch (const json::parse_error& e) {
                        std::cerr << "JSON Parse Error on topic " << topic << ": " << e.what() << std::endl;
                     }
                }
                break;
            }
            default:
                std::cerr << "Consume Error: " << msg->errstr() << std::endl;
                break;
        }
    }

    std::cout << "Shutting down..." << std::endl;
    kafkaConsumer.close();
    return 0;
}
