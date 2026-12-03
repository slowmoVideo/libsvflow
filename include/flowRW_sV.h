/*
slowmoVideo creates slow-motion videos from normal-speed videos.
Copyright (C) 2011  Simon A. Eugster (Granjow)  <simon.eu@gmail.com>

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifndef FLOWRW_SV_H
#define FLOWRW_SV_H

#include <string>
#include <stdexcept>

class FlowField_sV;

/**
  \brief Reads and writes Optical Flow fields.

  Version 1 (read and written):
  \code
  "flow_sV" 0x1(char) width(int32) height(int32)
  x0(float) y0(float) x1 y1 x2 y2 ... x[width*height-1] y[width*height-1]
  \endcode

  Version 2 (default for writing), all numbers little endian:
  \code
  "flow_sV" 0x2(char) width(int32) height(int32)
  encoding(uint8) reserved(3 bytes, 0) payloadSize(uint64) crc32(uint32, of the payload)
  payload
  \endcode
  Encoding 1: x0 y0 x1 y1 … as IEEE 754 half floats (16 bit; error < 0.02 px for flow below
  64 px). Version 2 files are written to a temporary file and renamed, so a crash never
  leaves a half-written file; a wrong size or checksum is reported when loading.

  Width and height should match the image resolution. The flow data describes the movement
  of each pixel in x and y direction.
  \see FlowField_sV
  */
class FlowRW_sV
{
public:

    /// Holds information about a flow file
    struct FlowInfo_sV {
        /// Flow field width
        int width;
        /// Flow field height
        int height;
        /// Flow field version for future changes in the file format
        char version;
        /// Magic number (first few bytes)
        std::string magic;
        /// Should be set to true if the flow is valid (valid magic number, valid version etc.)
        bool valid;
        /// Initially set to invalid.
        FlowInfo_sV() {
            magic = "flow_sV";
            version = '1';
            valid = false;
        }
    };

    struct FlowRWError : virtual public std::runtime_error {
        explicit FlowRWError(const std::string &msg) : runtime_error(msg) {}
    };

    /** \fn load(std::string)
      \return \c NULL, if the file could not be loaded, and the flow field otherwise.
      */
    /** \fn save(std::string, FlowField_sV*);
      \see FlowField_sV::FlowField_sV(int, int, float*, FlowField_sV::GLFormat)
      */
    /** \fn readInfo(std::string)
      \return Information about the flow file (like dimension); Does not read the whole file and is therefore faster than load(std::string).
      */
    /// Writes the flow field; version 1 or 2. Throws FlowRWError if the file cannot be written.
    static void save(std::string filename, FlowField_sV *flowField, int version = 2) noexcept(false);
    /// Reads version 1 and 2. Throws FlowRWError for unreadable, truncated or damaged files.
    static FlowField_sV* load(std::string filename) noexcept(false);

    static FlowInfo_sV readInfo(std::string filename);

private:
    static const std::string m_magicNumber;
    static const char m_version;
    static void saveV1(const std::string &filename, FlowField_sV *flowField);
    static void saveV2(const std::string &filename, FlowField_sV *flowField);
};

#endif // FLOWRW_SV_H
