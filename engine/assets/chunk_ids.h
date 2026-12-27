#pragma once
#include <cstdint>

// Chunk-IDs, die die Engine liest. Bedeutungen: Caliko06 docs/re/assets.md, Tabelle "Chunk ids".
namespace nfsu::chunk_id {

// Texturpakete (TPK)
constexpr uint32_t TexturePack = 0xb3300000;
constexpr uint32_t TexturePackHeaderContainer = 0xb3310000;
constexpr uint32_t TexturePackHeader = 0x33310001;
constexpr uint32_t TexturePackHashIndex = 0x33310002;
constexpr uint32_t TexturePackStreams = 0x33310003;
constexpr uint32_t TextureRecords = 0x33310004;
constexpr uint32_t TextureGpuEntries = 0x33310005;
constexpr uint32_t TexturePackData = 0xb3320000;
constexpr uint32_t TexturePackDataNode = 0x33320001;
constexpr uint32_t TexturePackPixels = 0x33320002;

// Modelle (Solids)
constexpr uint32_t SolidPack = 0x80134000;
constexpr uint32_t SolidList = 0x80134001;
constexpr uint32_t Solid = 0x80134010;
constexpr uint32_t SolidHeader = 0x00134011;
constexpr uint32_t SolidTextures = 0x00134012;
constexpr uint32_t SolidMaterials = 0x00134013;
constexpr uint32_t SolidMesh = 0x80134100;
constexpr uint32_t MeshHeader = 0x00134900;
constexpr uint32_t MeshVertices = 0x00134b01;
constexpr uint32_t MeshGroups = 0x00134b02;
constexpr uint32_t MeshIndices = 0x00134b03;

// Stadt-Sektionen (STREAM*.BUN)
constexpr uint32_t ScenerySection = 0x80034100;
constexpr uint32_t SceneryHeader = 0x00034101;
constexpr uint32_t SceneryModelSlots = 0x00034102;
constexpr uint32_t SceneryInstances = 0x00034103;

// Strecke (TRACKB*.lzc)
constexpr uint32_t TrackPathNodes = 0x00034149;
constexpr uint32_t DragCameras = 0x0003b200;

}  // namespace nfsu::chunk_id
