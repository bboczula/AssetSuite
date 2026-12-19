#pragma once

#include <vector>
#include <string>
#include <iostream>

#include "Handler.h"

// Up to three indices stored inline. A face is always a triangle (larger
// polygons are split when they are read), and a model can have millions of
// faces, so per-face heap allocations would dominate decoding time.
class FaceIndices
{
public:
	void push_back(unsigned int value)
	{
		if (count < Capacity)
		{
			values[count++] = value;
		}
	}
	void pop_back()
	{
		if (count)
		{
			--count;
		}
	}
	unsigned int back() const { return values[count - 1]; }
	size_t size() const { return count; }
	bool empty() const { return count == 0; }
	void clear() { count = 0; }
	unsigned int& operator[](size_t index) { return values[index]; }
	const unsigned int& operator[](size_t index) const { return values[index]; }

private:
	static constexpr unsigned char Capacity = 3;
	unsigned int values[Capacity] = {};
	unsigned char count = 0;
};

class Face
{
public:
	bool IsConvex();
	bool IsTriangle();
	bool IsQuad();
	friend std::ostream& operator<<(std::ostream& os, const Face& face)
	{
		os << face.vertexIndex[0] + 1 << "//" << face.normalIndex[0] + 1
			<< " " << face.vertexIndex[1] + 1 << "//" << face.normalIndex[1] + 1
			<< " " << face.vertexIndex[2] + 1 << "//" << face.normalIndex[2] + 1;
		return os;
	}
	FaceIndices vertexIndex;
	FaceIndices textureIndex;
	FaceIndices normalIndex;
	FaceIndices tangentIndex;
};

class FaceHandler : public Handler
{
public:
	bool Condition(const std::vector<std::string>& tokens);
	void Handle(const std::vector<std::string>& tokens) override;
	void Reset() override;
	std::vector<Face> faces;
};