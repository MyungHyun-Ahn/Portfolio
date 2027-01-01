#pragma once

class UWorld;
class SVerticalBox;
class STextBlock;

// 각 표시 대상이 독립적으로 소유한다. 같은 프레임에 받은 여러 타는 순서대로 띄운다.
class CDamageNumbers final
{
public:
	explicit CDamageNumbers(const UWorld& world);
	TSharedRef<SVerticalBox> GetRows() const;
	void Add(uint32 damage, FColor color);
	void Update();
	bool IsEmpty() const;
	void Clear();

private:
	struct SNumber
	{
		double m_hitSeconds;
		float m_offsetPx;
		TSharedRef<STextBlock> m_label;
	};

	const UWorld& m_world;
	TSharedRef<SVerticalBox> m_rows;
	TArray<SNumber> m_numbers;
};
