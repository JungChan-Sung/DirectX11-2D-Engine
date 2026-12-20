// 별도의 콘솔 테스트로 실행한다. 작업 디렉터리는 Config 폴더가 있는 저장소 루트이다.
#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>
#include "Engine/Config/EngineConfig.h"
#include "Engine/GameObject/GameObject.h"
#include "Engine/GameObject/Component/Transform.h"

namespace
{
	using Engine::GameObject::GameObject;
	using DirectX::XMFLOAT2;

	constexpr float tolerance = 0.0001f;

	void Check(bool condition, const char* message)
	{
		if (!condition)
		{
			throw std::runtime_error(message);
		}
	}

	bool Near(float actual, float expected)
	{
		return std::abs(actual - expected) <= tolerance * (1.0f + std::abs(expected));
	}

	void CheckVector(XMFLOAT2 actual, XMFLOAT2 expected, const char* message)
	{
		Check(Near(actual.x, expected.x) && Near(actual.y, expected.y), message);
	}

	void CheckMatrix(const DirectX::XMMATRIX& actual, const DirectX::XMMATRIX& expected, const char* message)
	{
		DirectX::XMFLOAT4X4 lhs;
		DirectX::XMFLOAT4X4 rhs;
		DirectX::XMStoreFloat4x4(&lhs, actual);
		DirectX::XMStoreFloat4x4(&rhs, expected);

		for (int row = 0; row < 4; ++row)
		{
			for (int column = 0; column < 4; ++column)
			{
				Check(Near(lhs.m[row][column], rhs.m[row][column]), message);
			}
		}
	}

	void CheckHierarchy()
	{
		GameObject root, middle, leaf, sibling;
		auto* a = root.GetTransform();
		auto* b = middle.GetTransform();
		auto* c = leaf.GetTransform();
		auto* d = sibling.GetTransform();
		a->AddChild(b);
		b->AddChild(c);
		d->SetParent(a);
		a->AddChild(nullptr);
		a->RemoveChild(nullptr);
		a->SetParent(c);
		a->SetParent(a);
		b->SetParent(a);
		d->RemoveChild(b);
		Check(a->GetParent() == nullptr && a->GetChilds().size() == 2, "invalid or duplicate parent");
		Check(b->GetParent() == a && c->GetParent() == b, "bidirectional links");

		a->SetLocalPosition(XMFLOAT2(3, 4));
		b->SetLocalPosition(XMFLOAT2(1, 0));
		c->SetLocalPosition(XMFLOAT2(0, 2));
		d->SetLocalPosition(XMFLOAT2(-1, 0));
		c->Update();
		CheckVector(c->GetPosition(), {4, 6}, "child-first update");

		// 같은 프레임에 부모를 다시 변경해도 갱신 이력과 캐시 유효성은 독립적이다.
		a->SetLocalScale(XMFLOAT2(2, 2));
		a->SetLocalRotationEuler(90.0f);
		a->SetPosition(XMFLOAT2(10, 20));
		c->Update();
		CheckVector(c->GetPosition(), {6, 22}, "grandchild after repeated writes");
		CheckVector(c->GetScale(), {2, 2}, "child scale propagation");
		Check(Near(c->GetRotationEuler(), 90.0f), "child rotation propagation");
		CheckVector(d->GetPosition(), {10, 18}, "sibling propagation");
		CheckMatrix(c->GetWorldMatrix(), c->GetLocalMatrix() * b->GetWorldMatrix(), "world matrix hierarchy");

		a->Update();
		b->Update();
		c->ResetUpdated();
		c->Update();
		Check(!c->IsUpdated(), "clean frame");
		a->SetPosition(XMFLOAT2(20, 30));
		a->SetPosition(XMFLOAT2(30, 40));
		c->Update();
		Check(c->IsUpdated(), "ancestor changed");
		CheckVector(c->GetPosition(), {26, 42}, "position-only propagation");
		CheckMatrix(c->GetWorldMatrix(), c->GetLocalMatrix() * b->GetWorldMatrix(), "repeated parent update");

		middle.SetActive(false);
		root.SetActive(false);
		root.SetActive(true);
		Check(!leaf.IsActive() && sibling.IsActive(), "inactive intermediate node");
		a->AddChild(c);
		Check(leaf.IsActive() && b->GetChilds().empty(), "reparent active state");
		CheckVector(c->GetLocalPosition(), {0, 2}, "keep local on reparent");
		a->RemoveChild(c);
		Check(c->GetParent() == nullptr && a->GetChilds().size() == 2, "detach");
		CheckVector(c->GetPosition(), {0, 2}, "detach recomputes world position");
	}

	void CheckMixedWrites()
	{
		GameObject root, child;
		auto* a = root.GetTransform();
		auto* b = child.GetTransform();
		const float ratio = Engine::EngineConfig::Instance()->WorldRatio();
		a->SetLocalPosition(XMFLOAT2(2, 3));
		a->SetRotationEuler(90.0f);
		a->SetLocalScale(XMFLOAT2(2, 2));
		a->Update();
		const DirectX::XMMATRIX expected = DirectX::XMMatrixScaling(2 * ratio, 2 * ratio, 1)
			* DirectX::XMMatrixRotationZ(DirectX::XM_PIDIV2) * DirectX::XMMatrixTranslation(2 * ratio, 3 * ratio, 0);
		CheckMatrix(a->GetWorldMatrix(), expected, "mixed root matrix");
		b->SetParent(a);
		b->SetPosition(XMFLOAT2(2, 7));
		b->SetLocalRotationEuler(15.0f);
		b->SetScale(XMFLOAT2(6, 8));
		CheckVector(b->GetLocalPosition(), {2, 0}, "inverse parent transform");
		CheckVector(b->GetLocalScale(), {3, 4}, "inverse scale");
		Check(Near(b->GetRotationEuler(), 105.0f), "mixed rotation");
		b->Update();
		CheckMatrix(b->GetWorldMatrix(), b->GetLocalMatrix() * expected, "mixed child matrix");
		b->SetPosition(XMFLOAT2(4, 4));
		b->SetLocalPosition(XMFLOAT2(1, 0));
		b->SetRotationEuler(30.0f);
		b->Update();
		CheckVector(b->GetPosition(), {2, 5}, "last local write");
		Check(Near(b->GetLocalRotationEuler(), -60.0f), "last world rotation");
		b->SetLocalPosition(XMFLOAT2(8, 0));
		b->SetPosition(XMFLOAT2(10, 5));
		a->SetLocalPosition(XMFLOAT2(10, 1));
		b->Update();
		CheckVector(b->GetLocalPosition(), {2, 0}, "world input survives parent change before update");
		b->SetPosition(XMFLOAT2(10, 7));
		b->SetParent(nullptr);
		CheckVector(b->GetLocalPosition(), {3, 0}, "pending world write resolved before detach");
	}

	void CheckDirections()
	{
		GameObject object;
		auto* t = object.GetTransform();
		t->SetLocalRotationEuler(20.0f);
		t->AdjustLocalRotationEuler(DirectX::XMVectorSet(0, 0, 5, 0));
		Check(Near(DirectX::XMVectorGetZ(t->GetLocalRotationVectorEuler()), 25.0f), "local Euler Z");
		t->AdjustRotationEuler(DirectX::XMVectorSet(0, 0, 65, 0));
		Check(Near(DirectX::XMVectorGetZ(t->GetRotationVectorEuler()), 90.0f), "world Euler Z");
		CheckVector(t->GetRight(), {0, 1}, "local right");
		CheckVector(t->GetUp(), {-1, 0}, "local up");
		t->SetLocalRotationQuaternion(DirectX::XMFLOAT4(0, 0, 0, 0));
		CheckVector(t->GetRight(), {1, 0}, "zero quaternion fallback");
		t->SetRotationQuaternion(DirectX::XMVectorSet(0, 0, 2, 2));
		CheckVector(t->GetUp(), {-1, 0}, "normalized quaternion");
	}

	void CheckParentLifetime()
	{
		GameObject child, other;
		auto* t = child.GetTransform();
		{
			GameObject root;
			root.GetTransform()->SetPosition(XMFLOAT2(4, 7));
			t->SetParent(root.GetTransform());
			other.GetTransform()->SetParent(root.GetTransform());
			t->SetPosition(XMFLOAT2(7, 8));
			root.SetActive(false);
		}

		Check(t->GetParent() == nullptr && other.GetTransform()->GetParent() == nullptr, "destroy parent first");
		Check(child.IsActive(), "restore active state");
		CheckVector(t->GetPosition(), {3, 1}, "local survives parent destruction");
		{
			GameObject temporary;
			temporary.GetTransform()->SetParent(t);
		}

		Check(t->GetChilds().empty(), "destroy child first");
		other.SetActive(false);
		t->SetParent(other.GetTransform());
		t->Release();
		t->Release();
		Check(child.IsActive() && other.GetTransform()->GetChilds().empty(), "release restores both links");
	}

	void CheckScaleAndPosition()
	{
		GameObject parent, child;
		auto* p = parent.GetTransform();
		auto* t = child.GetTransform();
		t->SetParent(p);
		p->SetLocalPosition(XMFLOAT2(-2, 1));
		p->SetLocalRotationEuler(90.0f);
		t->SetLocalPosition(XMFLOAT2(2, 1));
#if NON_UNIFORM_SCALING
		p->SetLocalScale(XMFLOAT2(2, 4));
		t->SetLocalRotationEuler(45.0f);
		t->Update();
		CheckVector(t->GetPosition(), {-6, 5}, "rotated nonuniform parent");
		CheckVector(t->GetScale(), {3, 3}, "projected scale");
		t->SetScale(XMFLOAT2(6, 9));
		t->Update();
		CheckVector(t->GetLocalScale(), {2, 3}, "inverse projected scale");
		CheckMatrix(t->GetWorldMatrix(), t->GetLocalMatrix() * p->GetWorldMatrix(), "preserve shear");
		t->SetLocalRotationEuler(0.0f);
		CheckVector(t->GetScale(), {4, 12}, "rotation affects projected scale");
#endif
		p->SetLocalScale(XMFLOAT2(0, 0));
		t->SetPosition(XMFLOAT2(5, 6));
		t->SetScale(XMFLOAT2(3, 4));
		t->Update();
		CheckVector(t->GetLocalPosition(), {2, 1}, "singular parent keeps local position");
		CheckVector(t->GetPosition(), {-2, 1}, "singular parent reachable world position");
		CheckVector(t->GetScale(), {0, 0}, "singular parent scale");
		p->SetScale(XMFLOAT2(1, 1));
		CheckVector(t->GetPosition(), {-3, 3}, "recover from zero scale");
	}

#if NON_UNIFORM_SCALING
	void CheckCollapsedAncestor()
	{
		GameObject root, middle, leaf;
		auto* a = root.GetTransform();
		auto* b = middle.GetTransform();
		auto* c = leaf.GetTransform();
		b->SetParent(a);
		c->SetParent(b);
		a->SetLocalScale(XMFLOAT2(0, 3));
		a->SetLocalRotationEuler(33.0f);
		b->SetLocalRotationEuler(17.0f);
		c->SetLocalPosition(XMFLOAT2(5, 7));
		c->Update();
		c->SetPosition(XMFLOAT2(2, -3));
		c->Update();
		CheckVector(c->GetLocalPosition(), {5, 7}, "singular rotated ancestor");
		a->SetLocalScale(XMFLOAT2(2, 3));
		c->SetPosition(XMFLOAT2(2, -3));
		c->Update();
		const float ratio = Engine::EngineConfig::Instance()->WorldRatio();
		const auto origin = DirectX::XMVector2TransformCoord(DirectX::XMVectorZero(), c->GetWorldMatrix());
		Check(Near(DirectX::XMVectorGetX(origin), 2 * ratio) && Near(DirectX::XMVectorGetY(origin), -3 * ratio), "invertible again");
	}

	// 행렬 곱을 기준으로 비교한다. 난수 시드를 고정해 같은 입력으로 재현할 수 있다.
	void CheckDeepHierarchy()
	{
		std::mt19937 random(5627u);
		std::uniform_real_distribution<float> size(0.7f, 1.5f);
		std::uniform_real_distribution<float> offset(-6.0f, 6.0f);
		std::uniform_real_distribution<float> angle(-170.0f, 170.0f);
		std::uniform_real_distribution<float> target(-9.0f, 9.0f);
		const float ratio = Engine::EngineConfig::Instance()->WorldRatio();
		const float inverseRatio = Engine::EngineConfig::Instance()->InverseWorldRatio();
		const auto toGameUnits = [inverseRatio](const DirectX::XMVECTOR& row)
		{
			return XMFLOAT2(DirectX::XMVectorGetX(row) * inverseRatio, DirectX::XMVectorGetY(row) * inverseRatio);
		};

		GameObject chain[5];
		auto* root = chain[0].GetTransform();
		auto* leaf = chain[4].GetTransform();
		for (int i = 1; i < 5; ++i)
		{
			chain[i].GetTransform()->SetParent(chain[i - 1].GetTransform());
		}

		for (int trial = 0; trial < 3000; ++trial)
		{
			DirectX::XMMATRIX expected = DirectX::XMMatrixScaling(ratio, ratio, 1.0f);
			for (int i = 0; i < 5; ++i)
			{
				auto* current = chain[i].GetTransform();
				XMFLOAT2 scale{ size(random), size(random) };
				const XMFLOAT2 position{ offset(random), offset(random) };
				const float degrees = angle(random);
				if (trial % 2 == 0 && i % 2 == 1)
				{
					scale.x = -scale.x;
				}

				current->SetLocalPosition(position);
				current->SetLocalRotationEuler(degrees);
				current->SetLocalScale(scale);
				expected = DirectX::XMMatrixScaling(scale.x, scale.y, 1.0f)
					* DirectX::XMMatrixRotationZ(DirectX::XMConvertToRadians(degrees))
					* DirectX::XMMatrixTranslation(position.x, position.y, 0.0f) * expected;
			}

			leaf->Update();
			for (int i = 0; i < 4; ++i)
			{
				chain[i].GetTransform()->Update();
			}

			const auto actual = leaf->GetWorldMatrix();
			for (int row : { 0, 1, 3 })
			{
				CheckVector(toGameUnits(actual.r[row]), toGameUnits(expected.r[row]), "deep world matrix");
			}

			CheckVector(leaf->GetPosition(), toGameUnits(expected.r[3]), "deep position");
			const XMFLOAT2 destination{ target(random), target(random) };
			leaf->SetPosition(destination);
			leaf->Update();
			const auto translation = leaf->GetWorldMatrix().r[3];
			CheckVector(toGameUnits(translation), destination, "deep inverse");

			root->SetLocalScale(XMFLOAT2(0, 3));
			leaf->SetLocalPosition(XMFLOAT2(5, 7));
			leaf->Update();
			leaf->SetPosition(XMFLOAT2(2, -3));
			leaf->Update();
			CheckVector(leaf->GetLocalPosition(), {5, 7}, "deep singular ancestor");
		}
	}
#endif
}

int main()
{
	if (!Engine::EngineConfig::Instance()->Initialize())
	{
		std::cerr << "EngineConfig initialization failed\n";
		Engine::EngineConfig::Destroy();
		return 1;
	}

	try
	{
		CheckHierarchy();
		CheckMixedWrites();
		CheckDirections();
		CheckParentLifetime();
		CheckScaleAndPosition();
#if NON_UNIFORM_SCALING
		CheckCollapsedAncestor();
		CheckDeepHierarchy();
#endif
	}
	catch (const std::exception& error)
	{
		std::cerr << "Transform test failed: " << error.what() << '\n';
		Engine::EngineConfig::Destroy();
		return 1;
	}

	Engine::EngineConfig::Destroy();
	std::cout << "Transform tests passed\n";
	return 0;
}
