#include <iostream>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <vector>
#include <string>
#include <sstream>

std::vector<unsigned char> parse_qname(const unsigned char *buffer, int &offset)
{
    std::vector<unsigned char> qname;
    int jumped = -1;
    int pos = offset;

    while (true)
    {
        unsigned char len = buffer[pos];
        if ((len & 0xC0) == 0xC0)
        {
            uint16_t pointer;
            std::memcpy(&pointer, buffer + pos, 2);
            pointer = ntohs(pointer) & 0x3FFF;
            if (jumped == -1)
                offset = pos + 2;
            pos = pointer;
        }
        else if (len == 0)
        {
            qname.push_back(0);
            if (jumped == -1)
                offset = pos + 1;
            break;
        }
        else
        {
            qname.push_back(len);
            pos++;
            for (int i = 0; i < len; i++)
            {
                qname.push_back(buffer[pos]);
                pos++;
            }
        }
    }
    return qname;
}

int main(int argc, char **argv)
{
    if (argc != 3 || std::string(argv[1]) != "--resolver")
    {
        std::cerr << "Usage: " << argv[0] << " --resolver <ip:port>" << std::endl;
        return 1;
    }

    std::string resolver_str = argv[2];
    auto colon = resolver_str.find(':');
    std::string resolver_ip = resolver_str.substr(0, colon);
    int resolver_port = std::stoi(resolver_str.substr(colon + 1));

    int udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
    if (udpSocket == -1)
    {
        perror("socket");
        return 1;
    }

    int reuse = 1;
    setsockopt(udpSocket, SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof(reuse));

    sockaddr_in serv_addr = {0};
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(2053);
    serv_addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(udpSocket, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) != 0)
    {
        perror("bind");
        return 1;
    }

    sockaddr_in clientAddress;
    socklen_t clientAddrLen = sizeof(clientAddress);
    char buffer[512];

    sockaddr_in resolver_addr = {0};
    resolver_addr.sin_family = AF_INET;
    resolver_addr.sin_port = htons(resolver_port);
    inet_pton(AF_INET, resolver_ip.c_str(), &resolver_addr.sin_addr);

    while (true)
    {
        int bytesRead = recvfrom(udpSocket, buffer, sizeof(buffer), 0, (struct sockaddr *)&clientAddress, &clientAddrLen);
        if (bytesRead <= 0)
            continue;

        // --- Parse header ---
        uint16_t req_id = ntohs(*(uint16_t *)(buffer));
        uint16_t req_flags = ntohs(*(uint16_t *)(buffer + 2));
        uint16_t opcode = (req_flags >> 11) & 0xF;
        uint16_t rd = (req_flags >> 8) & 0x1;
        uint16_t qdcount = ntohs(*(uint16_t *)(buffer + 4));

        int q_offset = 12;
        std::vector<std::vector<unsigned char>> questions;
        std::vector<uint16_t> qtypes, qclasses;

        for (int i = 0; i < qdcount; i++)
        {
            std::vector<unsigned char> qname = parse_qname((unsigned char *)buffer, q_offset);
            questions.push_back(qname);

            uint16_t qtype = ntohs(*(uint16_t *)(buffer + q_offset));
            q_offset += 2;
            uint16_t qclass = ntohs(*(uint16_t *)(buffer + q_offset));
            q_offset += 2;

            qtypes.push_back(qtype);
            qclasses.push_back(qclass);
        }

        // --- Prepare response ---
        unsigned char response[512];
        int offset = 0;

        uint16_t qr = 1 << 15; // QR=1
        uint16_t ra = 0 << 7;
        uint16_t rcode = 0;
        uint16_t resp_flags = qr | (opcode << 11) | (rd << 8) | ra | rcode;
        resp_flags = htons(resp_flags);

        *(uint16_t *)(response + offset) = htons(req_id);
        offset += 2;
        std::memcpy(response + offset, &resp_flags, 2);
        offset += 2;
        *(uint16_t *)(response + offset) = htons(qdcount);
        offset += 2;
        *(uint16_t *)(response + offset) = htons(qdcount); // ANCOUNT = qdcount
        offset += 2;
        *(uint16_t *)(response + offset) = htons(0); // NSCOUNT
        offset += 2;
        *(uint16_t *)(response + offset) = htons(0); // ARCOUNT
        offset += 2;

        for (int i = 0; i < qdcount; i++)
        {
            std::memcpy(response + offset, questions[i].data(), questions[i].size());
            offset += questions[i].size();
            *(uint16_t *)(response + offset) = htons(qtypes[i]);
            offset += 2;
            *(uint16_t *)(response + offset) = htons(qclasses[i]);
            offset += 2;
        }

        // --- Forward each question individually ---
        for (int i = 0; i < qdcount; i++)
        {
            unsigned char fwd_req[512];
            int fwd_len = 12 + questions[i].size() + 4;
            *(uint16_t *)(fwd_req) = htons(req_id);
            uint16_t fwd_flags = htons(0x0100); // standard query, RD
            std::memcpy(fwd_req + 2, &fwd_flags, 2);
            *(uint16_t *)(fwd_req + 4) = htons(1); // QDCOUNT
            *(uint16_t *)(fwd_req + 6) = htons(0);
            *(uint16_t *)(fwd_req + 8) = htons(0);
            *(uint16_t *)(fwd_req + 10) = htons(0);
            std::memcpy(fwd_req + 12, questions[i].data(), questions[i].size());
            *(uint16_t *)(fwd_req + 12 + questions[i].size()) = htons(qtypes[i]);
            *(uint16_t *)(fwd_req + 14 + questions[i].size()) = htons(qclasses[i]);

            sendto(udpSocket, fwd_req, fwd_len, 0, (struct sockaddr *)&resolver_addr, sizeof(resolver_addr));

            char fwd_resp[512];
            sockaddr_in tmp;
            socklen_t tmpLen = sizeof(tmp);
            int fwd_bytes = recvfrom(udpSocket, fwd_resp, sizeof(fwd_resp), 0, (struct sockaddr *)&tmp, &tmpLen);
            if (fwd_bytes > 0)
            {
                // Extract answer section from forwarded response
                int ans_offset = 12; // skip header
                uint16_t fwd_qdcount = ntohs(*(uint16_t *)(fwd_resp + 4));
                for (int j = 0; j < fwd_qdcount; j++)
                {
                    while (fwd_resp[ans_offset] != 0x00)
                    {
                        if ((fwd_resp[ans_offset] & 0xC0) == 0xC0)
                        {
                            ans_offset += 2;
                            break;
                        }
                        ans_offset++;
                    }
                    ans_offset += 5; // null + TYPE + CLASS
                }

                uint16_t fwd_ancount = ntohs(*(uint16_t *)(fwd_resp + 6));
                for (int j = 0; j < fwd_ancount; j++)
                {
                    while (fwd_resp[ans_offset] != 0x00)
                    {
                        if ((fwd_resp[ans_offset] & 0xC0) == 0xC0)
                        {
                            ans_offset += 2;
                            break;
                        }
                        ans_offset++;
                    }
                    ans_offset++;              // null terminator
                    std::memcpy(response + offset, fwd_resp + ans_offset - 1, fwd_bytes - ans_offset);
                    offset += fwd_bytes - ans_offset;
                }
            }
        }

        sendto(udpSocket, response, offset, 0, (struct sockaddr *)&clientAddress, sizeof(clientAddress));
    }

    close(udpSocket);
    return 0;
}
