/*
slowmoVideo creates slow-motion videos from normal-speed videos.
Copyright (C) 2011  Simon A. Eugster (Granjow)  <simon.eu@gmail.com>

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "../include/flowRW_sV.h"
#include "../include/flowField_sV.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>

const std::string FlowRW_sV::m_magicNumber = "flow_sV";
const char FlowRW_sV::m_version = 2;

namespace {

const uint8_t EncodingFloat16 = 1;
const size_t HeaderV1 = 7 + 1 + 4 + 4;
const size_t HeaderV2 = HeaderV1 + 1 + 3 + 8 + 4;

uint32_t crc32(const uint8_t *data, size_t length)
{
    static uint32_t table[256];
    static bool initialized = false;
    if (!initialized) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) {
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            }
            table[i] = c;
        }
        initialized = true;
    }
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < length; i++) {
        crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

/// float → IEEE 754 half, rounded to nearest even
uint16_t toHalf(float value)
{
    uint32_t f;
    std::memcpy(&f, &value, 4);
    const uint32_t sign = (f >> 16) & 0x8000u;
    const int32_t exponent = int32_t((f >> 23) & 0xFF) - 127 + 15;
    uint32_t mantissa = f & 0x7FFFFFu;

    if (((f >> 23) & 0xFF) == 0xFF) {                   // Inf, NaN
        return uint16_t(sign | 0x7C00u | (mantissa ? 0x200u : 0));
    }
    if (exponent >= 31) {                                // Too large: Inf
        return uint16_t(sign | 0x7C00u);
    }
    if (exponent <= 0) {                                 // Subnormal or zero
        if (exponent < -10) {
            return uint16_t(sign);
        }
        mantissa |= 0x800000u;
        const int shift = 14 - exponent;
        uint32_t half = mantissa >> shift;
        const uint32_t rest = mantissa & ((1u << shift) - 1);
        const uint32_t halfway = 1u << (shift - 1);
        if (rest > halfway || (rest == halfway && (half & 1))) {
            half++;
        }
        return uint16_t(sign | half);
    }
    uint32_t half = sign | (uint32_t(exponent) << 10) | (mantissa >> 13);
    const uint32_t rest = mantissa & 0x1FFFu;
    if (rest > 0x1000u || (rest == 0x1000u && (half & 1))) {
        half++;                                          // May carry into the exponent: correct
    }
    return uint16_t(half);
}

float fromHalf(uint16_t h)
{
    const uint32_t sign = uint32_t(h & 0x8000u) << 16;
    const uint32_t exponent = (h >> 10) & 0x1F;
    uint32_t mantissa = h & 0x3FFu;
    uint32_t f;
    if (exponent == 0) {
        if (mantissa == 0) {
            f = sign;
        } else {                                         // Subnormal: normalise
            int e = -1;
            do {
                e++;
                mantissa <<= 1;
            } while ((mantissa & 0x400u) == 0);
            f = sign | (uint32_t(127 - 15 - e) << 23) | ((mantissa & 0x3FFu) << 13);
        }
    } else if (exponent == 31) {
        f = sign | 0x7F800000u | (mantissa << 13);
    } else {
        f = sign | ((exponent - 15 + 127) << 23) | (mantissa << 13);
    }
    float value;
    std::memcpy(&value, &f, 4);
    return value;
}

void putLE(std::vector<uint8_t> &out, uint64_t value, int bytes)
{
    for (int i = 0; i < bytes; i++) {
        out.push_back(uint8_t(value >> (8 * i)));
    }
}

uint64_t getLE(const uint8_t *in, int bytes)
{
    uint64_t value = 0;
    for (int i = 0; i < bytes; i++) {
        value |= uint64_t(in[i]) << (8 * i);
    }
    return value;
}

}

void FlowRW_sV::save(std::string filename, FlowField_sV *flowField, int version)
{
    if (version == 1) {
        saveV1(filename, flowField);
    } else {
        saveV2(filename, flowField);
    }
}

void FlowRW_sV::saveV1(const std::string &filename, FlowField_sV *flowField)
{
    int width = flowField->width();
    int height = flowField->height();
    const char version = 1;

    float *data = flowField->data();
    std::ofstream file(filename.c_str(), std::ios_base::out | std::ios_base::binary);
    file.write((char*) m_magicNumber.c_str(), m_magicNumber.length()*sizeof(char));
    file.write(&version, sizeof(char));
    file.write((char*) &width, sizeof(int));
    file.write((char*) &height, sizeof(int));

    file.write((char*) data, sizeof(float)*flowField->dataSize());
    file.close();
    if (!file) {
        throw FlowRWError("Could not write the flow file " + filename);
    }
}

void FlowRW_sV::saveV2(const std::string &filename, FlowField_sV *flowField)
{
    const int width = flowField->width();
    const int height = flowField->height();
    const float *data = flowField->data();
    const size_t count = size_t(flowField->dataSize());

    std::vector<uint8_t> payload;
    payload.reserve(2 * count);
    for (size_t i = 0; i < count; i++) {
        putLE(payload, toHalf(data[i]), 2);
    }

    std::vector<uint8_t> header;
    header.insert(header.end(), m_magicNumber.begin(), m_magicNumber.end());
    header.push_back(2);
    putLE(header, uint32_t(width), 4);
    putLE(header, uint32_t(height), 4);
    header.push_back(EncodingFloat16);
    putLE(header, 0, 3);
    putLE(header, payload.size(), 8);
    putLE(header, crc32(payload.data(), payload.size()), 4);

    const std::string temp = filename + ".part";
    {
        std::ofstream file(temp.c_str(), std::ios_base::out | std::ios_base::binary | std::ios_base::trunc);
        file.write((const char *) header.data(), std::streamsize(header.size()));
        file.write((const char *) payload.data(), std::streamsize(payload.size()));
        file.close();
        if (!file) {
            std::remove(temp.c_str());
            throw FlowRWError("Could not write the flow file " + filename);
        }
    }
#ifdef _WIN32
    std::remove(filename.c_str()); // rename does not replace files on Windows
#endif
    if (std::rename(temp.c_str(), filename.c_str()) != 0) {
        std::remove(temp.c_str());
        throw FlowRWError("Could not rename the flow file to " + filename);
    }
}

FlowRW_sV::FlowInfo_sV FlowRW_sV::readInfo(std::string filename)
{
    FlowInfo_sV info;

    std::ifstream file(filename.c_str(), std::ios_base::in | std::ios_base::binary);

    char *magic = new char[m_magicNumber.size()+1];
    magic[m_magicNumber.size()] = 0;
    file.read(magic, sizeof(char)*m_magicNumber.size());
    file.read(&info.version, sizeof(char));
    info.magic = std::string(magic);
    delete[] magic;

    uint8_t size[8];
    file.read((char*) size, 8);
    info.width = int(getLE(size, 4));
    info.height = int(getLE(size + 4, 4));
    if (file.rdstate() == std::ios::goodbit) {
        if (info.magic.compare(m_magicNumber) == 0 && (info.version == 1 || info.version == 2)) {
            info.valid = true;
        }
    } else {
        std::cerr << "Failed to read width/height from " << filename << "." << std::endl;
    }
    file.close();

    return info;
}

FlowField_sV* FlowRW_sV::load(std::string filename)
{
    std::ifstream file(filename.c_str(), std::ios_base::in | std::ios_base::binary | std::ios_base::ate);
    if (!file) {
        throw FlowRWError("Could not open the flow file " + filename);
    }
    const std::streamoff fileSize = file.tellg();
    file.seekg(0);

    uint8_t header[HeaderV2];
    file.read((char*) header, HeaderV1);
    if (!file) {
        throw FlowRWError("The flow file " + filename + " is truncated (no header).");
    }
    if (std::memcmp(header, m_magicNumber.c_str(), m_magicNumber.size()) != 0) {
        throw FlowRWError("Not a flow file: " + filename);
    }
    const int version = header[7];
    const int64_t width = int32_t(getLE(header + 8, 4));
    const int64_t height = int32_t(getLE(header + 12, 4));
    if (width <= 0 || height <= 0 || width > 65536 || height > 65536) {
        throw FlowRWError("Invalid flow size in " + filename);
    }
    const uint64_t count = uint64_t(2 * width * height);

    if (version == 1) {
        if (uint64_t(fileSize) < HeaderV1 + count * sizeof(float)) {
            throw FlowRWError("The flow file " + filename + " is truncated.");
        }
        FlowField_sV *field = new FlowField_sV(int(width), int(height));
        file.read((char*) field->data(), std::streamsize(sizeof(float) * count));
        if (!file) {
            delete field;
            throw FlowRWError("Failed to read data from file " + filename);
        }
        return field;
    }
    if (version != 2) {
        throw FlowRWError("Unknown flow file version " + std::to_string(version) + " in " + filename);
    }

    file.read((char*) header + HeaderV1, HeaderV2 - HeaderV1);
    if (!file) {
        throw FlowRWError("The flow file " + filename + " is truncated (no header).");
    }
    const uint8_t encoding = header[HeaderV1];
    const uint64_t payloadSize = getLE(header + HeaderV1 + 4, 8);
    const uint32_t checksum = uint32_t(getLE(header + HeaderV1 + 12, 4));
    if (encoding != EncodingFloat16) {
        throw FlowRWError("Unknown flow encoding " + std::to_string(encoding) + " in " + filename);
    }
    if (payloadSize != 2 * count || uint64_t(fileSize) != HeaderV2 + payloadSize) {
        throw FlowRWError("The flow file " + filename + " is truncated or has a wrong size.");
    }
    std::vector<uint8_t> payload(payloadSize);
    file.read((char*) payload.data(), std::streamsize(payloadSize));
    if (!file) {
        throw FlowRWError("Failed to read data from file " + filename);
    }
    if (crc32(payload.data(), payload.size()) != checksum) {
        throw FlowRWError("The flow file " + filename + " is damaged (checksum mismatch).");
    }
    FlowField_sV *field = new FlowField_sV(int(width), int(height));
    float *data = field->data();
    for (uint64_t i = 0; i < count; i++) {
        data[i] = fromHalf(uint16_t(getLE(payload.data() + 2 * i, 2)));
    }
    return field;
}
