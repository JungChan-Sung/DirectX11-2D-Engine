#pragma once

#include <DirectXMath.h>
#include <type_traits>
#include <unordered_set>
#include "Engine/GameObject/Component/Component.h"

namespace Engine
{
	namespace GameObject
	{
		namespace Component
		{
			// 연산자 오버로딩(XMVECTOR, XMMATRIX)을 위해 사용
			using namespace DirectX;

			/**
			 * @brief 2D 게임 오브젝트의 로컬 및 월드 변환을 관리한다.
			 * @date 2024-10-14
			 * @details
			 * SRT 값은 게임 단위로 관리한다. 렌더링용 월드 행렬에만 WorldRatio를 적용한다.
			 * Update 호출 전까지 위치, 회전, 크기마다 마지막으로 지정한 좌표계를 우선한다.
			 * 행렬은 Update 시점 또는 갱신 전에 값이 필요한 경우에 계산한다.
			 * 비균일 크기와 회전으로 생긴 전단은 월드 행렬에 보존한다. GetScale은 회전 축에 투영한 크기를 반환한다.
			 * 2D 오일러 각도는 도 단위이며 벡터 오버로드는 Z 성분을 사용한다.
			 * 부모의 역변환이 불가능할 때 월드 위치를 지정하면 기존 로컬 위치를 유지한다.
			 */
			class Transform : public Component
			{
			private: // ==== [선언] ====
				// 더티비트 자료형
				using DirtyBit = unsigned int;
				// <트랜스폼 참조용 포인터>
				using ChildTransforms = std::unordered_set<Transform*>;

				// 로컬 행렬과 월드 행렬의 재계산 범위
				enum UpdateBits : DirtyBit
				{
					UPDATE_NONE = 0u,
					LOCAL_MATRIX = 1u << 3u,
					LOCAL_SCALE_MATRIX = 1u << 4u,
					LOCAL_ROTATION_MATRIX = 1u << 5u,
					LOCAL_TRANSLATION_MATRIX = 1u << 6u,
					SCALE = 1u << 7u,
					ROTATION = 1u << 8u,
					POSITION = 1u << 9u,
					WORLD_MATRIX = 1u << 10u,
					SCALE_MATRIX = 1u << 11u,
					ROTATION_MATRIX = 1u << 12u,
					TRANSLATION_MATRIX = 1u << 13u,

					SCALE_DIRTY = WORLD_MATRIX | SCALE | SCALE_MATRIX,
					ROTATION_DIRTY = WORLD_MATRIX | ROTATION | ROTATION_MATRIX,
					POSITION_DIRTY = WORLD_MATRIX | POSITION | TRANSLATION_MATRIX,
					ALL_WORLD_DIRTY = SCALE_DIRTY | ROTATION_DIRTY | POSITION_DIRTY
				};

				// 같은 항목에 로컬과 월드를 모두 지정하면 마지막 쓰기만 유지한다.
				enum SetBits : DirtyBit
				{
					SET_NONE = 0u,
					RECENT_LOCAL_SCALE_VALUE_UPDATED = 1u << 3u,
					RECENT_LOCAL_ROTATION_VALUE_UPDATED = 1u << 4u,
					RECENT_LOCAL_POSITION_VALUE_UPDATED = 1u << 5u,
					RECENT_SCALE_VALUE_UPDATED = 1u << 6u,
					RECENT_ROTATION_VALUE_UPDATED = 1u << 7u,
					RECENT_POSITION_VALUE_UPDATED = 1u << 8u,

					WORLD_VALUE_SET = RECENT_SCALE_VALUE_UPDATED | RECENT_ROTATION_VALUE_UPDATED | RECENT_POSITION_VALUE_UPDATED
				};

			private: // ==== [구성 요소] ====
				Transform* parent;		// 부모 트랜스폼 참조용 포인터
				ChildTransforms childs;	// 자식 트랜스폼 집합
				mutable DirtyBit updateBits;
				DirtyBit setBits;
				mutable bool isUpdated;
				mutable bool hasCollapsedAxis = false;

			private: // ==== [지역 좌표계 수치] ====
				// 마지막 설정값을 기준으로 반대 좌표계의 값을 캐시한다. const 조회에서도 변경된 항목을 계산할 수 있다.
				mutable DirectX::XMFLOAT2 localScale;		// 지역 좌표계 크기
				mutable DirectX::XMFLOAT4 localRotation;	// 지역 좌표계 회전(쿼터니언)
				mutable float localRotationEuler;			// 지역 좌표계 회전(오일러)
				mutable DirectX::XMFLOAT2 localPosition;	// 지역 좌표계 위치

			private: // ==== [지역 좌표계 행렬] ====
				mutable DirectX::XMFLOAT4X4 localMatrix;			// 지역 좌표계 행렬
				mutable DirectX::XMFLOAT4X4 localScaleMatrix;		// 지역 좌표계 크기 행렬
				mutable DirectX::XMFLOAT4X4 localRotationMatrix;	// 지역 좌표계 회전 행렬(쿼터니언)
				mutable DirectX::XMFLOAT4X4 localTranslationMatrix;	// 지역 좌표계 위치 행렬

			private: // ==== [월드 좌표계 수치] ====
				mutable DirectX::XMFLOAT2 scale;			// 월드 좌표계 크기
				mutable DirectX::XMFLOAT4 rotation;			// 월드 좌표계 회전(쿼터니언)
				mutable float rotationEuler;				// 월드 좌표계 회전(오일러)
				mutable DirectX::XMFLOAT2 position;			// 월드 좌표계 위치

			private: // ==== [월드 좌표계 행렬] ====
				mutable DirectX::XMFLOAT4X4 worldMatrix;		// 월드 좌표계 행렬
				mutable DirectX::XMFLOAT4X4 scaleMatrix;		// 월드 좌표계 크기 행렬
				mutable DirectX::XMFLOAT4X4 rotationMatrix;		// 월드 좌표계 회전 행렬(쿼터니언)
				mutable DirectX::XMFLOAT4X4 translationMatrix;	// 월드 좌표계 위치 행렬

			private: // ==== [방향 수치] ====
				mutable DirectX::XMFLOAT2 up;		// 지역 좌표계 기준 위쪽 방향
				mutable DirectX::XMFLOAT2 right;	// 지역 좌표계 기준 오른쪽 방향

			public: // ==== [생성자 및 소멸자] ====
				/** @param gameObject : 컴포넌트 소유자의 게임 오브젝트 참조용 포인터 */
				Transform(GameObject* gameObject);
				virtual ~Transform();
				Transform(const Transform&) = delete;
				Transform& operator=(const Transform&) = delete;
				Transform(Transform&&) = delete;
				Transform& operator=(Transform&&) = delete;

			public: // ==== [Setup(컴포넌트) 재정의] ====
				/**
				 * @brief 트랜스폼 자원 해제
				 * @details
				 * 양쪽 연결을 해제하고 살아 있는 자식은 로컬 변환을 유지한 채 루트로 분리한다.
				 */
				virtual void Release() override;

			public: // ==== [컴포넌트] ====
				// 단일 책임의 원칙에 따라 권장되지않으나 편의성을 위한 함수
				/**
				 * @brief 트랜스폼에서 게임 오브젝트의 컴포넌트 추가
				 * @return 추가된 컴포넌트 포인터
				 */
				template<typename T, typename = std::enable_if_t<std::is_base_of_v<Component, T>>>
				T* AddComponent()
				{
					// GameObject의 전방 선언만 존재하므로
					// GameObject::함수이름 으로 컴파일러에게 명시적으로 함수가 있음을 알림
					return owner->GameObject::AddComponent<T>();
				}
				/**
				 * @brief 트랜스폼에서 게임 오브젝트의 컴포넌트 추가
				 * @tparam addComponent : 추가할 외부 컴포넌트 참조용 포인터
				 * @return 컴포넌트 추가 성공 여부
				 */
				template<typename T, typename = std::enable_if_t<std::is_base_of_v<Component, T>>>
				bool AddComponent(const T* addComponent)
				{
					return owner->GameObject::AddComponent(addComponent);
				}
				/**
				 * @brief 트랜스폼에서 게임 오브젝트의 컴포넌트 제거
				 * @return 컴포넌트 제거 성공 여부
				 */
				template<typename T, typename = std::enable_if_t<std::is_base_of_v<Component, T>>>
				bool RemoveComponent()
				{
					return owner->GameObject::RemoveComponent<T>();
				}
				/**
				 * @brief 트랜스폼에서 게임 오브젝트의 컴포넌트 제거
				 * @tparam removeComponent : 제거할 외부 컴포넌트 참조용 포인터
				 * @return 컴포넌트 제거 성공 여부
				 */
				template<typename T, typename = std::enable_if_t<std::is_base_of_v<Component, T>>>
				bool RemoveComponent(const T* removeComponent)
				{
					return owner->GameObject::RemoveComponent(removeComponent);
				}
				/**
				 * @brief 트랜스폼에서 게임 오브젝트의 컴포넌트 획득
				 * @return 획득하려는 타입의 컴포넌트 참조용 포인터
				 */
				template<typename T, typename = std::enable_if_t<std::is_base_of_v<Component, T>>>
				T* GetComponent()
				{
					return owner->GameObject::GetComponent<T>();
				}
				/**
				 * @brief 트랜스폼에서 게임 오브젝트의 컴포넌트 획득
				 * @tparam getComponent : 존재 확인할 외부 컴포넌트 참조용 포인터
				 * @return 해당 컴포넌트의 존재 여부
				 */
				template<typename T, typename = std::enable_if_t<std::is_base_of_v<Component, T>>>
				bool GetComponent(const T* getComponent)
				{
					return owner->GameObject::GetComponent(getComponent);
				}

			public: // ==== [트랜스폼 동작] ====
				/**
				 * @brief 트랜스폼 갱신
				 * @date 2024-10-06
				 */
				void XM_CALLCONV Update();

			public: // ==== [자식 트랜스폼] ====
				/**
				 * @brief 자식 트랜스폼 추가
				 * @param child : 추가될 자식 참조용 포인터
				 */
				void AddChild(Transform* child);
				/**
				 * @brief 자식 트랜스폼 제거
				 * @param child : 제거될 자식 참조용 포인터
				 */
				void RemoveChild(Transform* child);
				/**
				 * @brief 자식 트랜스폼 갱신
				 * @date 2024-10-14
				 * @details
				 * 자식 게임 오브젝트의 갱신 비트와 부모 게임 오브젝트 활성화 여부 갱신
				 */
				void UpdateChilds();
				/**
				 * @brief 자식 게임 오브젝트의 부모 게임 오브젝트 활성화 여부 갱신
				 * @date 2024-10-14
				 * @param isActive : 활성화 여부
				 */
				void ParentActiveUpdateChilds(bool isActive);

			public: // ==== [좌표계 조정] ====
				/**
				 * @brief 지역 좌표계 크기 조정
				 * @date 2024-10-06
				 * @param localScaleValue : 조정할 지역 좌표계 크기 값
				 */
				void AdjustLocalScale(const DirectX::XMFLOAT2& localScaleValue);
				/**
				 * @brief 지역 좌표계 크기 조정
				 * @date 2024-10-06
				 * @param localScaleVector : 조정할 지역 좌표계 크기 벡터
				 */
				void XM_CALLCONV AdjustLocalScale(DirectX::FXMVECTOR localScaleVector);
				/**
				 * @brief 지역 좌표계 회전 조정
				 * @date 2024-10-06
				 * @param localRotationValue : 조정할 지역 좌표계 회전 값(오일러)
				 */
				void AdjustLocalRotationEuler(float localRotationValue);
				/**
				 * @brief 지역 좌표계 회전 조정
				 * @date 2024-10-06
				 * @param localRotationVector : 조정할 지역 좌표계 회전 벡터(오일러)
				 */
				void XM_CALLCONV AdjustLocalRotationEuler(DirectX::FXMVECTOR localRotationVector);
				/**
				 * @brief 지역 좌표계 회전 조정
				 * @date 2024-10-06
				 * @param localQuaternionValue : 조정할 지역 좌표계 회전 값(쿼터니언)
				 */
				void XM_CALLCONV AdjustLocalRotationQuaternion(const DirectX::XMFLOAT4 localQuaternionValue);
				/**
				 * @brief 지역 좌표계 회전 조정
				 * @date 2024-10-06
				 * @param localQuaternionVector : 조정할 지역 좌표계 회전 벡터(쿼터니언)
				 */
				void XM_CALLCONV AdjustLocalRotationQuaternion(DirectX::FXMVECTOR localQuaternionVector);
				/**
				 * @brief 지역 좌표계 위치 조정
				 * @date 2024-10-06
				 * @param localPositionValue : 조정할 지역 좌표계 위치 값
				 */
				void AdjustLocalPosition(const DirectX::XMFLOAT2& localPositionValue);
				/**
				 * @brief 지역 좌표계 위치 조정
				 * @date 2024-10-06
				 * @param localPositionVector : 조정할 지역 좌표계 위치 벡터
				 */
				void XM_CALLCONV AdjustLocalPosition(DirectX::FXMVECTOR localPositionVector);

				/**
				 * @brief 월드 좌표계 크기 조정
				 * @date 2024-10-06
				 * @param scaleValue : 조정할 월드 좌표계 크기 값
				 */
				void AdjustScale(const DirectX::XMFLOAT2& scaleValue);
				/**
				 * @brief 월드 좌표계 크기 조정
				 * @date 2024-10-06
				 * @param scaleVector : 조정할 월드 좌표계 크기 벡터
				 */
				void XM_CALLCONV AdjustScale(DirectX::FXMVECTOR scaleVector);
				/**
				 * @brief 월드 좌표계 회전 조정
				 * @date 2024-10-06
				 * @param rotationValue : 조정할 월드 좌표계 회전 값(오일러)
				 */
				void AdjustRotationEuler(float rotationValue);
				/**
				 * @brief 월드 좌표계 회전 조정
				 * @date 2024-10-06
				 * @param rotationVector : 조정할 월드 좌표계 회전 벡터(오일러)
				 */
				void XM_CALLCONV AdjustRotationEuler(DirectX::FXMVECTOR rotationVector);
				/**
				 * @brief 월드 좌표계 회전 조정
				 * @date 2024-10-06
				 * @param quaternionValue : 조정할 월드 좌표계 회전 값(쿼터니언)
				 */
				void XM_CALLCONV AdjustRotationQuaternion(const DirectX::XMFLOAT4& quaternionValue);
				/**
				 * @brief 월드 좌표계 회전 조정
				 * @date 2024-10-06
				 * @param quaternionVector : 조정할 월드 좌표계 회전 벡터(쿼터니언)
				 */
				void XM_CALLCONV AdjustRotationQuaternion(DirectX::FXMVECTOR quaternionVector);
				/**
				 * @brief 월드 좌표계 위치 조정
				 * @date 2024-10-06
				 * @param positionValue : 조정할 월드 좌표계 위치 값
				 */
				void AdjustPosition(const DirectX::XMFLOAT2& positionValue);
				/**
				 * @brief 월드 좌표계 위치 조정
				 * @date 2024-10-06
				 * @param positionVector : 조정할 월드 좌표계 위치 벡터
				 */
				void XM_CALLCONV AdjustPosition(DirectX::FXMVECTOR positionVector);

			public: // ==== [Set] ====
				/**
				 * @brief 트랜스폼은 활성화 여부에 상관 없이 무조건 활성화됨
				 * @param isActive : 트랜스폼 활성화 여부
				 * @deprecated
				 */
				virtual void SetActive(bool isActive) override;

				/**
				 * @brief 트랜스폼의 부모 설정
				 * @details
				 * 부모가 바뀌어도 로컬 변환을 유지한다. nullptr로 분리할 수 있다.
				 * 자기 자신이나 자손을 부모로 지정하면 기존 계층을 유지한다.
				 * @param parent : 부모 트랜스폼 참조용 포인터
				 */
				void SetParent(Transform* parent);

				/** @param localScaleValue : 지역 좌표계 크기 값 */
				void SetLocalScale(const DirectX::XMFLOAT2& localScaleValue);
				/** @param localScaleVector : 지역 좌표계 크기 벡터 */
				void XM_CALLCONV SetLocalScale(DirectX::FXMVECTOR localScaleVector);
				/** @param localRotationValue : 지역 좌표계 회전 값(오일러) */
				void SetLocalRotationEuler(float localRotationValue);
				/** @param localRotationVector : 지역 좌표계 회전 벡터(오일러) */
				void XM_CALLCONV SetLocalRotationEuler(DirectX::FXMVECTOR localRotationVector);
				/** @param localQuaternionValue : 지역 좌표계 회전 값(쿼터니언) */
				void SetLocalRotationQuaternion(const DirectX::XMFLOAT4& localQuaternionValue);
				/** @param localQuaternionVector : 지역 좌표계 회전 벡터(쿼터니언) */
				void XM_CALLCONV SetLocalRotationQuaternion(DirectX::FXMVECTOR localQuaternionVector);
				/** @param localPositionValue : 지역 좌표계 위치 값 */
				void SetLocalPosition(const DirectX::XMFLOAT2& localPositionValue);
				/** @param localPositionVector : 지역 좌표계 위치 벡터 */
				void XM_CALLCONV SetLocalPosition(DirectX::FXMVECTOR localPositionVector);

				/**
				 * @deprecated
				 * @param scaleValue : 월드 좌표계 크기 값
				 */
				void SetScale(const DirectX::XMFLOAT2& scaleValue);
				/**
				 * @deprecated
				 * @param scaleValue : 월드 좌표계 크기 벡터
				 */
				void XM_CALLCONV SetScale(DirectX::FXMVECTOR scaleVector);
				/** @param rotationValue : 월드 좌표계 회전 값(오일러) */
				void SetRotationEuler(float rotationValue);
				/** @param rotationVector : 월드 좌표계 회전 벡터(오일러) */
				void XM_CALLCONV SetRotationEuler(DirectX::FXMVECTOR rotationVector);
				/** @param quaternionValue : 월드 좌표계 회전 값(쿼터니언) */
				void SetRotationQuaternion(const DirectX::XMFLOAT4& quaternionValue);
				/** @param quaternionVector : 월드 좌표계 회전 벡터(쿼터니언) */
				void XM_CALLCONV SetRotationQuaternion(DirectX::FXMVECTOR quaternionVector);
				/** @param positionValue : 월드 좌표계 위치 값 */
				void SetPosition(const DirectX::XMFLOAT2& positionValue);
				/** @param positionVector : 월드 좌표계 위치 벡터 */
				void XM_CALLCONV SetPosition(DirectX::FXMVECTOR positionVector);

			public: // ==== [Get] ====
				/** @return 부모 트랜스폼 참조용 포인터 */
				Transform* GetParent() const;
				/** @return 자식 트랜스폼 참조용 포인터 집합 상수 참조형 */
				const std::unordered_set<Transform*>& GetChilds() const;

				/** @return 지역 좌표계 크기 값 */
				DirectX::XMFLOAT2 GetLocalScale();
				/** @return 지역 좌표계 크기 벡터 */
				DirectX::XMVECTOR XM_CALLCONV GetLocalScaleVector();
				/** @return 지역 좌표계 회전 값(오일러) */
				float GetLocalRotationEuler();
				/** @return 지역 좌표계 회전 벡터(오일러) */
				DirectX::XMVECTOR XM_CALLCONV GetLocalRotationVectorEuler();
				/** @return 지역 좌표계 회전 값(쿼터니언) */
				DirectX::XMFLOAT4 GetLocalRotationQuaternion();
				/** @return 지역 좌표계 회전 벡터(쿼터니언) */
				DirectX::XMVECTOR XM_CALLCONV GetLocalRotationVectorQuaternion();
				/** @return 지역 좌표계 위치 값 */
				DirectX::XMFLOAT2 GetLocalPosition();
				/** @return 지역 좌표계 위치 벡터 */
				DirectX::XMVECTOR XM_CALLCONV GetLocalPositionVector();

				/** @return 지역 좌표계 행렬 */
				DirectX::XMMATRIX XM_CALLCONV GetLocalMatrix() const;
				/** @return 지역 좌표계 크기 행렬 */
				DirectX::XMMATRIX XM_CALLCONV GetLocalScaleMatrix() const;
				/** @return 지역 좌표계 회전 행렬(쿼터니언) */
				DirectX::XMMATRIX XM_CALLCONV GetLocalRotationMatrix() const;
				/** @return 지역 좌표계 위치 행렬 */
				DirectX::XMMATRIX XM_CALLCONV GetLocalTranslationMatrix() const;

				/** @return 월드 좌표계 크기 값 */
				DirectX::XMFLOAT2 GetScale();
				/** @return 월드 좌표계 크기 벡터 */
				DirectX::XMVECTOR XM_CALLCONV GetScaleVector();
				/** @return 월드 좌표계 회전 값(오일러) */
				float GetRotationEuler();
				/** @return 월드 좌표계 회전 벡터(오일러) */
				DirectX::XMVECTOR XM_CALLCONV GetRotationVectorEuler();
				/** @return 월드 좌표계 회전 값(쿼터니언) */
				DirectX::XMFLOAT4 GetRotationQuaternion();
				/** @return 월드 좌표계 회전 벡터(쿼터니언) */
				DirectX::XMVECTOR XM_CALLCONV GetRotationVectorQuaternion();
				/** @return 월드 좌표계 위치 값 */
				DirectX::XMFLOAT2 GetPosition();
				/** @return 월드 좌표계 위치 벡터 */
				DirectX::XMVECTOR XM_CALLCONV GetPositionVector();

				/** @return 월드 좌표계 행렬 */
				DirectX::XMMATRIX XM_CALLCONV GetWorldMatrix() const;
				/** @return 월드 좌표계 크기 행렬 */
				DirectX::XMMATRIX XM_CALLCONV GetScaleMatrix() const;
				/** @return 월드 좌표계 회전 행렬(쿼터니언) */
				DirectX::XMMATRIX XM_CALLCONV GetRotationMatrix() const;
				/** @return 월드 좌표계 위치 행렬 */
				DirectX::XMMATRIX XM_CALLCONV GetTranslationMatrix() const;

				/** @return 지역 좌표계 위쪽 방향 값 */
				DirectX::XMFLOAT2 GetUp() const;
				/** @return 지역 좌표계 위쪽 방향 벡터 */
				DirectX::XMVECTOR XM_CALLCONV GetUpVector() const;
				/** @return 지역 좌표계 오른쪽 방향 값 */
				DirectX::XMFLOAT2 GetRight() const;
				/** @return 지역 좌표계 오른쪽 방향 벡터 */
				DirectX::XMVECTOR XM_CALLCONV GetRightVector() const;

			public: // ==== [트랜스폼 갱신] ====
				/** @return 트랜스폼 갱신 되었는지 여부 */
				bool IsUpdated() const;
				/** @brief 트랜스폼 갱신 되었는지 여부 리셋 */
				void ResetUpdated();

			private:
				void MarkChanged(SetBits source);
				void InvalidateWorld(DirtyBit changes);
				void Refresh() const;
				void ResolveRotation() const;
				void ResolveScale() const;
				void ResolvePosition() const;
				void UpdateLocalMatrices() const;
				void UpdateWorldMatrices() const;
			};
		} // Component
	} // GameObject
} // Engine
