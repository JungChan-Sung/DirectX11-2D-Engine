#include "Transform.h"
#include <cmath>
#include <limits>
#include "CommonUtility/Utility/DirectXMathExtend.h"
#include "Engine/Config/EngineConfig.h"
#include "Engine/GameObject/GameObject.h"

namespace Engine
{
	namespace GameObject
	{
		namespace Component
		{
			namespace
			{
				// 길이가 0인 쿼터니언은 항등 회전으로 처리한다.
				DirectX::XMVECTOR XM_CALLCONV NormalizeRotation(DirectX::FXMVECTOR value)
				{
					const float lengthSquared = DirectX::XMVectorGetX(DirectX::XMQuaternionLengthSq(value));
					if (!std::isfinite(lengthSquared) || lengthSquared <= (std::numeric_limits<float>::min)())
					{
						return DirectX::XMQuaternionIdentity();
					}

					return DirectX::XMQuaternionNormalize(value);
				}

				float XM_CALLCONV RotationDegrees(DirectX::FXMVECTOR rotation)
				{
					return CommonUtility::DirectXMathExtend::ToEulerAngle(rotation).z * CommonUtility::DirectXMathExtend::XM_RAD2DEG;
				}
			}

			Transform::Transform(GameObject* gameObject) : Component(gameObject),
				parent(nullptr), updateBits(UpdateBits::UPDATE_NONE), setBits(SetBits::SET_NONE), isUpdated(false),
				localScale(1.0f, 1.0f), localRotation(0.0f, 0.0f, 0.0f, 1.0f), localRotationEuler(0.0f), localPosition(0.0f, 0.0f),
				scale(1.0f, 1.0f), rotation(0.0f, 0.0f, 0.0f, 1.0f), rotationEuler(0.0f), position(0.0f, 0.0f)
			{
				// 지역 좌표계 행렬 초기화
				DirectX::XMStoreFloat4x4(&localMatrix, DirectX::XMMatrixIdentity());
				DirectX::XMStoreFloat4x4(&localScaleMatrix, DirectX::XMMatrixIdentity());
				DirectX::XMStoreFloat4x4(&localRotationMatrix, DirectX::XMMatrixIdentity());
				DirectX::XMStoreFloat4x4(&localTranslationMatrix, DirectX::XMMatrixIdentity());

				// 월드 좌표계 행렬 초기화
				const float worldRatio = EngineConfig::Instance()->WorldRatio();
				DirectX::XMStoreFloat4x4(&scaleMatrix, DirectX::XMMatrixScaling(worldRatio, worldRatio, 1.0f)); // 월드 크기 행렬은 값이 월드 비율이 곱해진 값으로 존재
				DirectX::XMStoreFloat4x4(&rotationMatrix, DirectX::XMMatrixIdentity());
				DirectX::XMStoreFloat4x4(&translationMatrix, DirectX::XMMatrixIdentity()); // 월드 위치 행렬도 크기 행렬과 마찬가지지만 처음 위치는 0이므로 기본 값으로 초기화
				worldMatrix = scaleMatrix; // 초기 크기 행렬과 월드 행렬은 같은 값

				// 지역 좌표계 기준 방향 초기화
				DirectX::XMStoreFloat2(&up, CommonUtility::DirectXMathExtend::up);
				DirectX::XMStoreFloat2(&right, CommonUtility::DirectXMathExtend::right);
			}

			Transform::~Transform()
			{
				Release();
			}

			void Transform::Release()
			{
				// SetParent가 이 집합에서 자신을 제거하므로 반복자를 보관하지 않는다.
				while (!childs.empty())
				{
					(*childs.begin())->SetParent(nullptr);
				}

				SetParent(nullptr);
			}

			void XM_CALLCONV Transform::Update()
			{
				Refresh();
				setBits = SET_NONE;
			}

			void Transform::Refresh() const
			{
				if (updateBits == UPDATE_NONE)
				{
					return;
				}

				// isUpdated는 프레임 중 갱신 이력이다. 같은 프레임의 추가 변경은 비트로 판별한다.
				if (parent != nullptr)
				{
					parent->Refresh();
				}

				if (updateBits & ROTATION)
				{
					ResolveRotation();
				}

				// 비균일 크기가 적용된 계층에서는 회전에 따라 월드 크기도 달라진다.
				if (updateBits & SCALE)
				{
					ResolveScale();
				}

				if (updateBits & POSITION)
				{
					ResolvePosition();
				}

				if (updateBits & LOCAL_MATRIX)
				{
					UpdateLocalMatrices();
				}

				if (updateBits & WORLD_MATRIX)
				{
					UpdateWorldMatrices();
				}

				updateBits = UPDATE_NONE;
				isUpdated = true;
			}

			void Transform::MarkChanged(SetBits source)
			{
				DirtyBit changes;
				switch (source)
				{
				case RECENT_LOCAL_SCALE_VALUE_UPDATED:
				case RECENT_SCALE_VALUE_UPDATED:
					setBits &= ~(RECENT_LOCAL_SCALE_VALUE_UPDATED | RECENT_SCALE_VALUE_UPDATED);
					updateBits |= LOCAL_SCALE_MATRIX;
					changes = SCALE_DIRTY;
					break;

				case RECENT_LOCAL_ROTATION_VALUE_UPDATED:
				case RECENT_ROTATION_VALUE_UPDATED:
					setBits &= ~(RECENT_LOCAL_ROTATION_VALUE_UPDATED | RECENT_ROTATION_VALUE_UPDATED);
					updateBits |= LOCAL_ROTATION_MATRIX;
					changes = ROTATION_DIRTY;
					if (parent != nullptr)
					{
						changes |= SCALE_DIRTY;
					}
					break;

				case RECENT_LOCAL_POSITION_VALUE_UPDATED:
				case RECENT_POSITION_VALUE_UPDATED:
					setBits &= ~(RECENT_LOCAL_POSITION_VALUE_UPDATED | RECENT_POSITION_VALUE_UPDATED);
					updateBits |= LOCAL_TRANSLATION_MATRIX;
					changes = POSITION_DIRTY;
					break;

				default:
					return;
				}

				setBits |= source;
				updateBits |= LOCAL_MATRIX;
				InvalidateWorld(changes);
			}

			void Transform::InvalidateWorld(DirtyBit changes)
			{
				// 같은 변경을 여러 번 기록해도 이미 표시된 하위 트리는 다시 순회하지 않는다.
				if ((updateBits & changes) == changes)
				{
					return;
				}

				updateBits |= changes;

				// 부모의 회전과 크기는 자식의 위치에도 영향을 준다.
				DirtyBit childChanges = changes | POSITION_DIRTY;
				if (changes & ROTATION)
				{
					childChanges |= SCALE_DIRTY;
				}

				for (Transform* child : childs)
				{
					child->InvalidateWorld(childChanges);
				}
			}

			void Transform::AddChild(Transform* child)
			{
				if (child != nullptr)
				{
					child->SetParent(this);
				}
			}

			void Transform::RemoveChild(Transform* child)
			{
				if (child != nullptr && child->parent == this)
				{
					child->SetParent(nullptr);
				}
			}

			void Transform::UpdateChilds()
			{
				for (Transform* child : childs)
				{
					child->InvalidateWorld(ALL_WORLD_DIRTY);
				}

				ParentActiveUpdateChilds(owner == nullptr || owner->IsActive());
			}

			void Transform::ParentActiveUpdateChilds(bool isActive)
			{
				for (Transform* child : childs)
				{
					GameObject* childOwner = child->GetGameObject();
					if (childOwner != nullptr)
					{
						childOwner->SetParentActive(isActive);
					}

					// 중간 부모가 비활성 상태라면 그 아래의 자식도 비활성 상태를 유지한다.
					child->ParentActiveUpdateChilds(childOwner != nullptr ? childOwner->IsActive() : isActive);
				}
			}

			void Transform::AdjustLocalScale(const DirectX::XMFLOAT2& delta)
			{
				AdjustLocalScale(DirectX::XMLoadFloat2(&delta));
			}

			void XM_CALLCONV Transform::AdjustLocalScale(DirectX::FXMVECTOR delta)
			{
				SetLocalScale(GetLocalScaleVector() + delta);
			}

			void Transform::AdjustLocalRotationEuler(float degrees)
			{
				SetLocalRotationEuler(GetLocalRotationEuler() + degrees);
			}

			void XM_CALLCONV Transform::AdjustLocalRotationEuler(DirectX::FXMVECTOR degrees)
			{
				AdjustLocalRotationEuler(DirectX::XMVectorGetZ(degrees));
			}

			void XM_CALLCONV Transform::AdjustLocalRotationQuaternion(const DirectX::XMFLOAT4 value)
			{
				AdjustLocalRotationQuaternion(DirectX::XMLoadFloat4(&value));
			}

			void XM_CALLCONV Transform::AdjustLocalRotationQuaternion(DirectX::FXMVECTOR value)
			{
				SetLocalRotationQuaternion(DirectX::XMQuaternionMultiply(GetLocalRotationVectorQuaternion(), value));
			}

			void Transform::AdjustLocalPosition(const DirectX::XMFLOAT2& delta)
			{
				AdjustLocalPosition(DirectX::XMLoadFloat2(&delta));
			}

			void XM_CALLCONV Transform::AdjustLocalPosition(DirectX::FXMVECTOR delta)
			{
				SetLocalPosition(GetLocalPositionVector() + delta);
			}

			void Transform::AdjustScale(const DirectX::XMFLOAT2& delta)
			{
				AdjustScale(DirectX::XMLoadFloat2(&delta));
			}

			void XM_CALLCONV Transform::AdjustScale(DirectX::FXMVECTOR delta)
			{
				SetScale(GetScaleVector() + delta);
			}

			void Transform::AdjustRotationEuler(float degrees)
			{
				SetRotationEuler(GetRotationEuler() + degrees);
			}

			void XM_CALLCONV Transform::AdjustRotationEuler(DirectX::FXMVECTOR degrees)
			{
				AdjustRotationEuler(DirectX::XMVectorGetZ(degrees));
			}

			void Transform::AdjustRotationQuaternion(const DirectX::XMFLOAT4& value)
			{
				AdjustRotationQuaternion(DirectX::XMLoadFloat4(&value));
			}

			void XM_CALLCONV Transform::AdjustRotationQuaternion(DirectX::FXMVECTOR value)
			{
				SetRotationQuaternion(DirectX::XMQuaternionMultiply(GetRotationVectorQuaternion(), value));
			}

			void Transform::AdjustPosition(const DirectX::XMFLOAT2& delta)
			{
				AdjustPosition(DirectX::XMLoadFloat2(&delta));
			}

			void XM_CALLCONV Transform::AdjustPosition(DirectX::FXMVECTOR delta)
			{
				SetPosition(GetPositionVector() + delta);
			}

			void Transform::SetActive(bool)
			{
				// 트랜스폼 자체는 항상 활성화한다. 계층 활성화는 GameObject에서 관리한다.
				isActive = true;
			}

			void Transform::SetParent(Transform* newParent)
			{
				if (parent == newParent)
				{
					return;
				}

				for (Transform* ancestor = newParent; ancestor != nullptr; ancestor = ancestor->parent)
				{
					if (ancestor == this)
					{
						return;
					}
				}

				// 부모 교체 직전의 월드 입력도 기존 부모 기준의 로컬 값으로 확정한다.
				if (setBits & WORLD_VALUE_SET)
				{
					Refresh();
				}

				if (newParent != nullptr)
				{
					newParent->childs.insert(this);
				}

				if (parent != nullptr)
				{
					parent->childs.erase(this);
				}

				parent = newParent;
				setBits = SET_NONE;
				InvalidateWorld(ALL_WORLD_DIRTY);

				const bool parentActive = parent == nullptr || parent->owner == nullptr || parent->owner->IsActive();
				if (owner != nullptr)
				{
					owner->SetParentActive(parentActive);
				}

				ParentActiveUpdateChilds(owner != nullptr ? owner->IsActive() : parentActive);
			}

			void Transform::SetLocalScale(const DirectX::XMFLOAT2& value)
			{
				localScale = value;
				MarkChanged(RECENT_LOCAL_SCALE_VALUE_UPDATED);
			}

			void XM_CALLCONV Transform::SetLocalScale(DirectX::FXMVECTOR value)
			{
				DirectX::XMStoreFloat2(&localScale, value);
				MarkChanged(RECENT_LOCAL_SCALE_VALUE_UPDATED);
			}

			void Transform::SetLocalRotationEuler(float degrees)
			{
				localRotationEuler = degrees;
				localRotation = CommonUtility::DirectXMathExtend::ToQuarternion(DirectX::XMFLOAT3(0.0f, 0.0f, DirectX::XMConvertToRadians(degrees)));
				MarkChanged(RECENT_LOCAL_ROTATION_VALUE_UPDATED);
			}

			void XM_CALLCONV Transform::SetLocalRotationEuler(DirectX::FXMVECTOR degrees)
			{
				SetLocalRotationEuler(DirectX::XMVectorGetZ(degrees));
			}

			void Transform::SetLocalRotationQuaternion(const DirectX::XMFLOAT4& value)
			{
				SetLocalRotationQuaternion(DirectX::XMLoadFloat4(&value));
			}

			void XM_CALLCONV Transform::SetLocalRotationQuaternion(DirectX::FXMVECTOR value)
			{
				const DirectX::XMVECTOR normalized = NormalizeRotation(value);
				DirectX::XMStoreFloat4(&localRotation, normalized);
				localRotationEuler = RotationDegrees(normalized);
				MarkChanged(RECENT_LOCAL_ROTATION_VALUE_UPDATED);
			}

			void Transform::SetLocalPosition(const DirectX::XMFLOAT2& value)
			{
				localPosition = value;
				MarkChanged(RECENT_LOCAL_POSITION_VALUE_UPDATED);
			}

			void XM_CALLCONV Transform::SetLocalPosition(DirectX::FXMVECTOR value)
			{
				DirectX::XMStoreFloat2(&localPosition, value);
				MarkChanged(RECENT_LOCAL_POSITION_VALUE_UPDATED);
			}

			void Transform::SetScale(const DirectX::XMFLOAT2& value)
			{
				scale = value;
				MarkChanged(RECENT_SCALE_VALUE_UPDATED);
			}

			void XM_CALLCONV Transform::SetScale(DirectX::FXMVECTOR value)
			{
				DirectX::XMStoreFloat2(&scale, value);
				MarkChanged(RECENT_SCALE_VALUE_UPDATED);
			}

			void Transform::SetRotationEuler(float degrees)
			{
				rotationEuler = degrees;
				rotation = CommonUtility::DirectXMathExtend::ToQuarternion(DirectX::XMFLOAT3(0.0f, 0.0f, DirectX::XMConvertToRadians(degrees)));
				MarkChanged(RECENT_ROTATION_VALUE_UPDATED);
			}

			void XM_CALLCONV Transform::SetRotationEuler(DirectX::FXMVECTOR degrees)
			{
				SetRotationEuler(DirectX::XMVectorGetZ(degrees));
			}

			void Transform::SetRotationQuaternion(const DirectX::XMFLOAT4& value)
			{
				SetRotationQuaternion(DirectX::XMLoadFloat4(&value));
			}

			void XM_CALLCONV Transform::SetRotationQuaternion(DirectX::FXMVECTOR value)
			{
				const DirectX::XMVECTOR normalized = NormalizeRotation(value);
				DirectX::XMStoreFloat4(&rotation, normalized);
				rotationEuler = RotationDegrees(normalized);
				MarkChanged(RECENT_ROTATION_VALUE_UPDATED);
			}

			void Transform::SetPosition(const DirectX::XMFLOAT2& value)
			{
				position = value;
				MarkChanged(RECENT_POSITION_VALUE_UPDATED);
			}

			void XM_CALLCONV Transform::SetPosition(DirectX::FXMVECTOR value)
			{
				DirectX::XMStoreFloat2(&position, value);
				MarkChanged(RECENT_POSITION_VALUE_UPDATED);
			}

			Transform* Transform::GetParent() const
			{
				return parent;
			}

			const std::unordered_set<Transform*>& Transform::GetChilds() const
			{
				return childs;
			}

			DirectX::XMFLOAT2 Transform::GetLocalScale()
			{
				if (setBits & RECENT_SCALE_VALUE_UPDATED)
				{
					Refresh();
				}

				return localScale;
			}

			DirectX::XMVECTOR XM_CALLCONV Transform::GetLocalScaleVector()
			{
				if (setBits & RECENT_SCALE_VALUE_UPDATED)
				{
					Refresh();
				}

				return DirectX::XMLoadFloat2(&localScale);
			}

			float Transform::GetLocalRotationEuler()
			{
				if (setBits & RECENT_ROTATION_VALUE_UPDATED)
				{
					Refresh();
				}

				return localRotationEuler;
			}

			DirectX::XMVECTOR XM_CALLCONV Transform::GetLocalRotationVectorEuler()
			{
				if (setBits & RECENT_ROTATION_VALUE_UPDATED)
				{
					Refresh();
				}

				return DirectX::XMVectorSet(0.0f, 0.0f, localRotationEuler, 0.0f);
			}

			DirectX::XMFLOAT4 Transform::GetLocalRotationQuaternion()
			{
				if (setBits & RECENT_ROTATION_VALUE_UPDATED)
				{
					Refresh();
				}

				return localRotation;
			}

			DirectX::XMVECTOR XM_CALLCONV Transform::GetLocalRotationVectorQuaternion()
			{
				if (setBits & RECENT_ROTATION_VALUE_UPDATED)
				{
					Refresh();
				}

				return DirectX::XMLoadFloat4(&localRotation);
			}

			DirectX::XMFLOAT2 Transform::GetLocalPosition()
			{
				if (setBits & RECENT_POSITION_VALUE_UPDATED)
				{
					Refresh();
				}

				return localPosition;
			}

			DirectX::XMVECTOR XM_CALLCONV Transform::GetLocalPositionVector()
			{
				if (setBits & RECENT_POSITION_VALUE_UPDATED)
				{
					Refresh();
				}

				return DirectX::XMLoadFloat2(&localPosition);
			}

			DirectX::XMMATRIX XM_CALLCONV Transform::GetLocalMatrix() const
			{
				Refresh();
				return DirectX::XMLoadFloat4x4(&localMatrix);
			}

			DirectX::XMMATRIX XM_CALLCONV Transform::GetLocalScaleMatrix() const
			{
				Refresh();
				return DirectX::XMLoadFloat4x4(&localScaleMatrix);
			}

			DirectX::XMMATRIX XM_CALLCONV Transform::GetLocalRotationMatrix() const
			{
				Refresh();
				return DirectX::XMLoadFloat4x4(&localRotationMatrix);
			}

			DirectX::XMMATRIX XM_CALLCONV Transform::GetLocalTranslationMatrix() const
			{
				Refresh();
				return DirectX::XMLoadFloat4x4(&localTranslationMatrix);
			}

			DirectX::XMFLOAT2 Transform::GetScale()
			{
				Refresh();

				return scale;
			}

			DirectX::XMVECTOR XM_CALLCONV Transform::GetScaleVector()
			{
				Refresh();

				return DirectX::XMLoadFloat2(&scale);
			}

			float Transform::GetRotationEuler()
			{
				Refresh();

				return rotationEuler;
			}

			DirectX::XMVECTOR XM_CALLCONV Transform::GetRotationVectorEuler()
			{
				Refresh();

				return DirectX::XMVectorSet(0.0f, 0.0f, rotationEuler, 0.0f);
			}

			DirectX::XMFLOAT4 Transform::GetRotationQuaternion()
			{
				Refresh();

				return rotation;
			}

			DirectX::XMVECTOR XM_CALLCONV Transform::GetRotationVectorQuaternion()
			{
				Refresh();

				return DirectX::XMLoadFloat4(&rotation);
			}

			DirectX::XMFLOAT2 Transform::GetPosition()
			{
				Refresh();

				return position;
			}

			DirectX::XMVECTOR XM_CALLCONV Transform::GetPositionVector()
			{
				Refresh();

				return DirectX::XMLoadFloat2(&position);
			}

			DirectX::XMMATRIX XM_CALLCONV Transform::GetWorldMatrix() const
			{
				Refresh();
				return DirectX::XMLoadFloat4x4(&worldMatrix);
			}

			DirectX::XMMATRIX XM_CALLCONV Transform::GetScaleMatrix() const
			{
				Refresh();
				return DirectX::XMLoadFloat4x4(&scaleMatrix);
			}

			DirectX::XMMATRIX XM_CALLCONV Transform::GetRotationMatrix() const
			{
				Refresh();
				return DirectX::XMLoadFloat4x4(&rotationMatrix);
			}

			DirectX::XMMATRIX XM_CALLCONV Transform::GetTranslationMatrix() const
			{
				Refresh();
				return DirectX::XMLoadFloat4x4(&translationMatrix);
			}

			DirectX::XMFLOAT2 Transform::GetUp() const
			{
				Refresh();
				return up;
			}

			DirectX::XMVECTOR XM_CALLCONV Transform::GetUpVector() const
			{
				Refresh();
				return DirectX::XMLoadFloat2(&up);
			}

			DirectX::XMFLOAT2 Transform::GetRight() const
			{
				Refresh();
				return right;
			}

			DirectX::XMVECTOR XM_CALLCONV Transform::GetRightVector() const
			{
				Refresh();
				return DirectX::XMLoadFloat2(&right);
			}

			bool Transform::IsUpdated() const
			{
				return isUpdated;
			}

			void Transform::ResetUpdated()
			{
				isUpdated = false;
			}

			void Transform::ResolveRotation() const
			{
				if (setBits & RECENT_ROTATION_VALUE_UPDATED)
				{
					if (parent == nullptr)
					{
						localRotation = rotation;
						localRotationEuler = rotationEuler;
					}
					else
					{
						const DirectX::XMVECTOR inverse = DirectX::XMQuaternionConjugate(DirectX::XMLoadFloat4(&parent->rotation));
						const DirectX::XMVECTOR value = NormalizeRotation(DirectX::XMQuaternionMultiply(DirectX::XMLoadFloat4(&rotation), inverse));
						DirectX::XMStoreFloat4(&localRotation, value);
						localRotationEuler = RotationDegrees(value);
					}

					updateBits |= LOCAL_MATRIX | LOCAL_ROTATION_MATRIX;
				}
				else if (parent == nullptr)
				{
					rotation = localRotation;
					rotationEuler = localRotationEuler;
				}
				else
				{
					const DirectX::XMVECTOR value = NormalizeRotation(DirectX::XMQuaternionMultiply(
						DirectX::XMLoadFloat4(&localRotation), DirectX::XMLoadFloat4(&parent->rotation)));
					DirectX::XMStoreFloat4(&rotation, value);
					rotationEuler = RotationDegrees(value);
				}

				if (updateBits & LOCAL_ROTATION_MATRIX)
				{
					const DirectX::XMMATRIX matrix = DirectX::XMMatrixRotationQuaternion(DirectX::XMLoadFloat4(&localRotation));
					DirectX::XMStoreFloat4x4(&localRotationMatrix, matrix);
					DirectX::XMStoreFloat2(&up, DirectX::XMVector2TransformNormal(CommonUtility::DirectXMathExtend::up, matrix));
					DirectX::XMStoreFloat2(&right, DirectX::XMVector2TransformNormal(CommonUtility::DirectXMathExtend::right, matrix));
				}

				DirectX::XMStoreFloat4x4(&rotationMatrix, DirectX::XMMatrixRotationQuaternion(DirectX::XMLoadFloat4(&rotation)));
			}

			void Transform::ResolveScale() const
			{
				DirectX::XMFLOAT2 factor(1.0f, 1.0f);
				if (parent != nullptr)
				{
#if NON_UNIFORM_SCALING
					// 회전된 로컬 축을 월드 회전 축에 투영한다. 전단은 합성 행렬에 그대로 보존한다.
					const DirectX::XMMATRIX basis = DirectX::XMLoadFloat4x4(&localRotationMatrix) * DirectX::XMLoadFloat4x4(&parent->worldMatrix);
					const DirectX::XMMATRIX axes = DirectX::XMLoadFloat4x4(&rotationMatrix);
					const float inverseRatio = EngineConfig::Instance()->InverseWorldRatio();
					factor.x = DirectX::XMVectorGetX(DirectX::XMVector2Dot(basis.r[0], axes.r[0])) * inverseRatio;
					factor.y = DirectX::XMVectorGetX(DirectX::XMVector2Dot(basis.r[1], axes.r[1])) * inverseRatio;
#else
					factor = parent->scale;
#endif
				}

				if (setBits & RECENT_SCALE_VALUE_UPDATED)
				{
					// 0으로 축소된 축에서는 직전 로컬 크기를 유지한다.
					if (std::abs(factor.x) > std::numeric_limits<float>::epsilon())
					{
						localScale.x = scale.x / factor.x;
					}

					if (std::abs(factor.y) > std::numeric_limits<float>::epsilon())
					{
						localScale.y = scale.y / factor.y;
					}

					updateBits |= LOCAL_MATRIX | LOCAL_SCALE_MATRIX;
				}

				scale = DirectX::XMFLOAT2(localScale.x * factor.x, localScale.y * factor.y);
				// 조상에서 소실된 축은 하위 회전으로 복원되지 않는다. 행렬식의 반올림 오차와 구분한다.
				hasCollapsedAxis = localScale.x == 0.0f || localScale.y == 0.0f || (parent != nullptr && parent->hasCollapsedAxis);
			}

			void Transform::ResolvePosition() const
			{
				if (parent == nullptr)
				{
					if (setBits & RECENT_POSITION_VALUE_UPDATED)
					{
						localPosition = position;
						updateBits |= LOCAL_MATRIX | LOCAL_TRANSLATION_MATRIX;
					}
					else
					{
						position = localPosition;
					}

					return;
				}

				const DirectX::XMMATRIX parentWorld = DirectX::XMLoadFloat4x4(&parent->worldMatrix);
				if (setBits & RECENT_POSITION_VALUE_UPDATED)
				{
					// 역행렬이 없는 부모에서는 기존 로컬 위치를 유지한다.
					const float determinant = DirectX::XMVectorGetX(DirectX::XMMatrixDeterminant(parentWorld));
					if (!parent->hasCollapsedAxis && std::isfinite(determinant) && std::abs(determinant) > std::numeric_limits<float>::epsilon())
					{
						const DirectX::XMVECTOR target = DirectX::XMLoadFloat2(&position) * EngineConfig::Instance()->WorldRatio();
						const DirectX::XMVECTOR value = DirectX::XMVector2TransformCoord(target, DirectX::XMMatrixInverse(nullptr, parentWorld));
						if (!DirectX::XMVector2IsNaN(value) && !DirectX::XMVector2IsInfinite(value))
						{
							DirectX::XMStoreFloat2(&localPosition, value);
							updateBits |= LOCAL_MATRIX | LOCAL_TRANSLATION_MATRIX;
							return;
						}
					}
				}

				const DirectX::XMVECTOR value = DirectX::XMVector2TransformCoord(DirectX::XMLoadFloat2(&localPosition), parentWorld);
				DirectX::XMStoreFloat2(&position, value * EngineConfig::Instance()->InverseWorldRatio());
			}

			void Transform::UpdateLocalMatrices() const
			{
				if (updateBits & LOCAL_SCALE_MATRIX)
				{
					DirectX::XMStoreFloat4x4(&localScaleMatrix, DirectX::XMMatrixScaling(localScale.x, localScale.y, 1.0f));
				}

				if (updateBits & LOCAL_TRANSLATION_MATRIX)
				{
					DirectX::XMStoreFloat4x4(&localTranslationMatrix, DirectX::XMMatrixTranslation(localPosition.x, localPosition.y, 0.0f));
				}

				const DirectX::XMMATRIX matrix = DirectX::XMLoadFloat4x4(&localScaleMatrix)
					* DirectX::XMLoadFloat4x4(&localRotationMatrix)
					* DirectX::XMLoadFloat4x4(&localTranslationMatrix);
				DirectX::XMStoreFloat4x4(&localMatrix, matrix);
			}

			void Transform::UpdateWorldMatrices() const
			{
				const float worldRatio = EngineConfig::Instance()->WorldRatio();
				if (updateBits & SCALE_MATRIX)
				{
					DirectX::XMStoreFloat4x4(&scaleMatrix, DirectX::XMMatrixScaling(scale.x * worldRatio, scale.y * worldRatio, 1.0f));
				}

				if (updateBits & TRANSLATION_MATRIX)
				{
					DirectX::XMStoreFloat4x4(&translationMatrix, DirectX::XMMatrixTranslation(position.x * worldRatio, position.y * worldRatio, 0.0f));
				}

				// 렌더링 배율은 루트에서 한 번만 적용한다. 자식은 부모의 실제 합성 행렬을 사용한다.
				if (parent != nullptr)
				{
					DirectX::XMStoreFloat4x4(&worldMatrix, DirectX::XMLoadFloat4x4(&localMatrix) * DirectX::XMLoadFloat4x4(&parent->worldMatrix));
				}
				else
				{
					const DirectX::XMMATRIX matrix = DirectX::XMLoadFloat4x4(&scaleMatrix)
						* DirectX::XMLoadFloat4x4(&rotationMatrix)
						* DirectX::XMLoadFloat4x4(&translationMatrix);
					DirectX::XMStoreFloat4x4(&worldMatrix, matrix);
				}
			}
		} // Component
	} // GameObject
} // Engine
