#include <iostream>
#include <string>
#include <vector>
#include <csignal>
#include <atomic>
#include <thread>
#include <chrono>

#include "zmq.hpp"
#include "json.hpp"
#include <librdkafka/rdkafkacpp.h>

using json = nlohmann::json;

std::atomic<bool> run(true);

void signal_handler(int) {
    run = false;
}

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

    // Kafka Configuration
    std::string brokers = "localhost:9092";
    std::cout << "Initializing Kafka Producer on " << brokers << "..." << std::endl;
    KafkaProducer kafkaProducer(brokers);

    // ZMQ Configuration
    zmq::context_t context(1);
    zmq::socket_t subscriber(context, ZMQ_SUB);
    
    std::cout << "Connecting to ZMQ Publisher on tcp://localhost:5555..." << std::endl;
    try {
        subscriber.connect("tcp://localhost:5555");
        
        // Subscribe to all topics we are interested in
        const char *topics[] = {"user", "tick", "order", "deal", "position", "config"};
        for(const char* topic : topics) {
             subscriber.set(zmq::sockopt::subscribe, topic);
             std::cout << "Subscribed to topic: " << topic << std::endl;
        }

    } catch (const zmq::error_t& e) {
        std::cerr << "ZMQ Connection failed: " << e.what() << std::endl;
        return 1;
    }

    std::cout << "Gateway running. Press Ctrl+C to stop." << std::endl;

    while (run) {
        zmq::message_t msg;
        try {
            // Receive multi-part message? or single string "topic json"?
            // The publisher code says: string message = topic + " " + payload.dump(); 
            // It sends a single message frame.
            
            zmq::recv_result_t res = subscriber.recv(msg, zmq::recv_flags::none);
            if (res) {
                std::string received(static_cast<char*>(msg.data()), msg.size());
                
                // Parse topic
                size_t spacePos = received.find(' ');
                if (spacePos != std::string::npos) {
                    std::string topic = received.substr(0, spacePos);
                    std::string payload = received.substr(spacePos + 1);
                    
                    std::cout << "Forwarding [" << topic << "]: " << payload << std::endl;
                    
                    kafkaProducer.publish(topic, payload);
                }
            }
        } catch (const zmq::error_t& e) {
             if (e.num() != ETERM) { // Ignore context termination
                 std::cerr << "ZMQ Receive error: " << e.what() << std::endl;
             }
        }
    }

    std::cout << "Shutting down..." << std::endl;
    kafkaProducer.flush();
    return 0;
}
