// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Named.h"

#include "EspIds.h"

namespace Named
{
	namespace
	{
		std::mutex g_mtx;

		// what a slot was made from: the game's item (kept by its form, so a load order change finds it), the quality, the
		// bonus it was made with, and its name
		struct Slot
		{
			bool         used = false;
			RE::FormID   src = 0;
			std::uint8_t quality = 1;
			float        bonus = 0.0f;
			std::string  name;
		};
		std::array<Slot, EspIds::kSlots> g_weap, g_armo;
		bool                              g_esp = false;

		RE::TESObjectWEAP* WeapSlot(int a_k)
		{
			auto* dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<RE::TESObjectWEAP>(EspIds::kFirstWeapon + static_cast<RE::FormID>(a_k), EspIds::kPlugin) : nullptr;
		}
		RE::TESObjectARMO* ArmoSlot(int a_k)
		{
			auto* dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<RE::TESObjectARMO>(EspIds::kFirstArmor + static_cast<RE::FormID>(a_k), EspIds::kPlugin) : nullptr;
		}
		RE::BGSConstructibleObject* TemperSlot(bool a_armor, int a_k)
		{
			auto* dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm<RE::BGSConstructibleObject>((a_armor ? EspIds::kFirstArmorTemper : EspIds::kFirstWeaponTemper) + static_cast<RE::FormID>(a_k), EspIds::kPlugin) :
			            nullptr;
		}

		// the game item's own tempering recipe: made into it at the grindstone (weapons) or the workbench (armor)
		RE::BGSConstructibleObject* TemperOf(RE::TESBoundObject* a_item)
		{
			auto* dh = RE::TESDataHandler::GetSingleton();
			if (!dh || !a_item) {
				return nullptr;
			}
			const char* want = a_item->IsWeapon() ? "CraftingSmithingSharpeningWheel" : "CraftingSmithingArmorTable";
			RE::BGSConstructibleObject* any = nullptr;
			for (auto* c : dh->GetFormArray<RE::BGSConstructibleObject>()) {
				if (!c || c->createdItem != a_item || !c->benchKeyword) {
					continue;
				}
				const char* ed = c->benchKeyword->GetFormEditorID();
				if (ed && _stricmp(ed, want) == 0) {
					return c;
				}
				// (a mod's own improving bench: anything but the forge and the smelter)
				if (ed && _stricmp(ed, "CraftingSmithingForge") != 0 && _stricmp(ed, "CraftingSmelter") != 0 && _stricmp(ed, "CraftingTanningRack") != 0) {
					any = c;
				}
			}
			return any;
		}

		// the tempering recipe made the game item's: its ingredients, conditions and bench (none: it can't be improved)
		void BindTemper(bool a_armor, int a_k, RE::TESBoundObject* a_made, RE::TESBoundObject* a_src)
		{
			auto* dst = TemperSlot(a_armor, a_k);
			if (!dst) {
				return;
			}
			auto* src = TemperOf(a_src);
			if (!src) {
				dst->createdItem = nullptr;  // (nothing to improve it with: no recipe)
				return;
			}
			dst->requiredItems.CopyComponent(&src->requiredItems);
			RE::TESConditionItem*  head = nullptr;
			RE::TESConditionItem** tail = &head;
			for (auto* c = src->conditions.head; c; c = c->next) {
				auto* n = new RE::TESConditionItem();
				n->data = c->data;
				n->next = nullptr;
				*tail = n;
				tail = &n->next;
			}
			dst->conditions.head = head;  // (the old list, if any, is left: a few bytes)
			dst->benchKeyword = src->benchKeyword;
			dst->createdItem = a_made;
			dst->data.numConstructed = 1;
		}

		template <class T, class C>
		void CopyPart(T* a_dst, T* a_src)
		{
			static_cast<C*>(a_dst)->CopyComponent(static_cast<C*>(a_src));
		}

		int Scaled(double a_v, float a_bonus) { return static_cast<int>(std::lround(a_v * (1.0 + a_bonus / 100.0))); }

		bool BindWeapon(int a_k)
		{
			auto&      sl = g_weap[a_k];
			auto*      dst = WeapSlot(a_k);
			auto*      src = RE::TESForm::LookupByID<RE::TESObjectWEAP>(sl.src);
			if (!dst || !src) {
				return false;
			}
			dst->boundData = src->boundData;
			CopyPart<RE::TESObjectWEAP, RE::TESModelTextureSwap>(dst, src);
			CopyPart<RE::TESObjectWEAP, RE::TESEnchantableForm>(dst, src);
			CopyPart<RE::TESObjectWEAP, RE::TESValueForm>(dst, src);
			CopyPart<RE::TESObjectWEAP, RE::TESWeightForm>(dst, src);
			CopyPart<RE::TESObjectWEAP, RE::TESAttackDamageForm>(dst, src);
			CopyPart<RE::TESObjectWEAP, RE::BGSKeywordForm>(dst, src);
			dst->equipSlot = src->equipSlot;
			dst->pickupSound = src->pickupSound, dst->putdownSound = src->putdownSound;
			dst->blockBashImpactDataSet = src->blockBashImpactDataSet, dst->altBlockMaterialType = src->altBlockMaterialType;
			dst->weaponData = src->weaponData;
			dst->criticalData = src->criticalData;
			dst->scopeArt = src->scopeArt;
			dst->attackSound = src->attackSound, dst->attackSound2D = src->attackSound2D, dst->attackLoopSound = src->attackLoopSound, dst->attackFailSound = src->attackFailSound;
			dst->idleSound = src->idleSound, dst->equipSound = src->equipSound, dst->unequipSound = src->unequipSound;
			dst->impactDataSet = src->impactDataSet;
			dst->firstPersonModelObject = src->firstPersonModelObject;
			dst->embeddedNode = src->embeddedNode;
			dst->soundLevel = src->soundLevel;
			dst->templateWeapon = nullptr;
			// what the quality earns: its damage and its worth
			dst->attackDamage = static_cast<std::uint16_t>(std::clamp(Scaled(src->attackDamage, sl.bonus), src->attackDamage > 0 ? 1 : 0, 65535));
			dst->value = (std::max)(1, Scaled(src->value, sl.bonus));
			dst->fullName = sl.name.c_str();
			BindTemper(false, a_k, dst, src);
			return true;
		}

		bool BindArmor(int a_k)
		{
			auto& sl = g_armo[a_k];
			auto* dst = ArmoSlot(a_k);
			auto* src = RE::TESForm::LookupByID<RE::TESObjectARMO>(sl.src);
			if (!dst || !src) {
				return false;
			}
			dst->boundData = src->boundData;
			dst->race = src->race;
			CopyPart<RE::TESObjectARMO, RE::TESEnchantableForm>(dst, src);
			CopyPart<RE::TESObjectARMO, RE::TESValueForm>(dst, src);
			CopyPart<RE::TESObjectARMO, RE::TESWeightForm>(dst, src);
			CopyPart<RE::TESObjectARMO, RE::TESBipedModelForm>(dst, src);
			CopyPart<RE::TESObjectARMO, RE::BGSBipedObjectForm>(dst, src);
			CopyPart<RE::TESObjectARMO, RE::BGSKeywordForm>(dst, src);
			dst->equipSlot = src->equipSlot;
			dst->pickupSound = src->pickupSound, dst->putdownSound = src->putdownSound;
			dst->blockBashImpactDataSet = src->blockBashImpactDataSet, dst->altBlockMaterialType = src->altBlockMaterialType;
			dst->armorAddons = src->armorAddons;
			dst->templateArmor = nullptr;
			// a shield's record flag, and whether it can be worn
			constexpr std::uint32_t kKeep = RE::TESObjectARMO::RecordFlags::kShield | RE::TESObjectARMO::RecordFlags::kNonPlayable;
			dst->formFlags = (dst->formFlags & ~kKeep) | (src->formFlags & kKeep);
			// what the quality earns: its armor rating and its worth
			dst->armorRating = static_cast<std::uint32_t>((std::max)(0, Scaled(src->armorRating, sl.bonus)));
			dst->value = (std::max)(1, Scaled(src->value, sl.bonus));
			dst->fullName = sl.name.c_str();
			BindTemper(true, a_k, dst, src);
			return true;
		}

		void Unbind(bool a_armor, int a_k)
		{
			if (a_armor) {
				if (auto* f = ArmoSlot(a_k)) {
					f->fullName = "Hearthforge Armor";
				}
			} else if (auto* f = WeapSlot(a_k)) {
				f->fullName = "Hearthforge Weapon";
			}
			if (auto* c = TemperSlot(a_armor, a_k)) {
				c->createdItem = nullptr;
			}
		}
	}

	bool EspLoaded() { return g_esp; }

	void OnDataLoaded()
	{
		auto* dh = RE::TESDataHandler::GetSingleton();
		g_esp = dh && dh->LookupLoadedLightModByName(EspIds::kPlugin) != nullptr;
		if (!g_esp && dh) {
			g_esp = dh->LookupModByName(EspIds::kPlugin) != nullptr;  // (loaded as a full plugin)
		}
		if (!g_esp) {
			spdlog::warn("{} isn't enabled: what's forged by hand stays the game's own item (no named items)", EspIds::kPlugin);
			return;
		}
		int ok = 0;
		for (int k = 0; k < EspIds::kSlots; ++k) {
			ok += WeapSlot(k) && ArmoSlot(k) && TemperSlot(false, k) && TemperSlot(true, k) ? 1 : 0;
			Unbind(false, k);
			Unbind(true, k);
		}
		spdlog::info("{}: {} of {} slots for named items found", EspIds::kPlugin, ok, EspIds::kSlots);
	}

	double StatOf(RE::TESBoundObject* a_item)
	{
		if (auto* w = a_item ? a_item->As<RE::TESObjectWEAP>() : nullptr) {
			return w->attackDamage;
		}
		if (auto* a = a_item ? a_item->As<RE::TESObjectARMO>() : nullptr) {
			return a->armorRating / 100.0;
		}
		return 0.0;
	}
	double StatAt(RE::TESBoundObject* a_item, float a_bonus)
	{
		if (auto* w = a_item ? a_item->As<RE::TESObjectWEAP>() : nullptr) {
			return std::clamp(Scaled(w->attackDamage, a_bonus), w->attackDamage > 0 ? 1 : 0, 65535);
		}
		if (auto* a = a_item ? a_item->As<RE::TESObjectARMO>() : nullptr) {
			return (std::max)(0, Scaled(a->armorRating, a_bonus)) / 100.0;
		}
		return 0.0;
	}

	RE::TESBoundObject* Give(RE::TESBoundObject* a_plain, int a_quality, float a_bonus, std::string& a_name)
	{
		auto* pc = RE::PlayerCharacter::GetSingleton();
		if (!a_plain || !pc || a_quality == 1 || !g_esp) {
			return a_plain;
		}
		const bool armor = a_plain->IsArmor();
		auto&      slots = armor ? g_armo : g_weap;
		int        slot = -1;
		{
			std::lock_guard lk(g_mtx);
			const RE::FormID src = a_plain->GetFormID();
			for (int i = 0; i < EspIds::kSlots && slot < 0; ++i) {
				const auto& s = slots[i];
				if (s.used && s.src == src && s.quality == a_quality && std::abs(s.bonus - a_bonus) < 0.01f && s.name == a_name) {
					slot = i;  // (the same made before)
				}
			}
			if (slot < 0) {
				for (int i = 0; i < EspIds::kSlots && slot < 0; ++i) {
					if (!slots[i].used) {
						slots[i] = { true, src, static_cast<std::uint8_t>(a_quality), a_bonus, a_name };
						if (armor ? BindArmor(i) : BindWeapon(i)) {
							slot = i;
						} else {
							slots[i] = {};
							break;
						}
					}
				}
			}
		}
		RE::TESBoundObject* made = slot < 0 ? nullptr : armor ? static_cast<RE::TESBoundObject*>(ArmoSlot(slot)) : static_cast<RE::TESBoundObject*>(WeapSlot(slot));
		if (!made) {
			spdlog::warn("Couldn't make the named {} (all {} {} slots used?): the game's own is kept", a_name, EspIds::kSlots, armor ? "armor" : "weapon");
			a_name = a_plain->GetName() ? a_plain->GetName() : a_name;
			return a_plain;
		}
		pc->RemoveItem(a_plain, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
		pc->AddObjectToContainer(made, nullptr, 1, nullptr);
		spdlog::info("Gave {} ({} slot {:03}, {:08X}) for {:08X}: {:+.0f}%, {} -> {}", a_name, armor ? "armor" : "weapon", slot, made->GetFormID(), a_plain->GetFormID(), a_bonus,
			StatOf(a_plain), StatOf(made));
		return made;
	}

	void Save(SKSE::SerializationInterface* a_intfc)
	{
		std::lock_guard lk(g_mtx);
		if (!a_intfc->OpenRecord('HFNI', 1)) {
			return;
		}
		std::uint32_t n = 0;
		for (const auto* arr : { &g_weap, &g_armo }) {
			for (const auto& s : *arr) {
				n += s.used;
			}
		}
		a_intfc->WriteRecordData(n);
		for (std::uint8_t kind = 0; kind < 2; ++kind) {
			const auto& arr = kind ? g_armo : g_weap;
			for (int i = 0; i < EspIds::kSlots; ++i) {
				const auto& s = arr[i];
				if (!s.used) {
					continue;
				}
				const auto idx = static_cast<std::uint16_t>(i);
				const auto len = static_cast<std::uint16_t>((std::min)(s.name.size(), std::size_t{ 512 }));
				a_intfc->WriteRecordData(kind);
				a_intfc->WriteRecordData(idx);
				a_intfc->WriteRecordData(s.src);
				a_intfc->WriteRecordData(s.quality);
				a_intfc->WriteRecordData(s.bonus);
				a_intfc->WriteRecordData(len);
				if (len) {
					a_intfc->WriteRecordData(s.name.data(), len);
				}
			}
		}
	}

	void Load(SKSE::SerializationInterface* a_intfc)
	{
		Revert(a_intfc);
		std::lock_guard lk(g_mtx);
		std::uint32_t type = 0, version = 0, length = 0;
		while (a_intfc->GetNextRecordInfo(type, version, length)) {
			if (type != 'HFNI') {
				continue;
			}
			std::uint32_t n = 0;
			a_intfc->ReadRecordData(n);
			int bound = 0, lost = 0;
			for (std::uint32_t i = 0; i < n; ++i) {
				std::uint8_t  kind = 0;
				std::uint16_t idx = 0, len = 0;
				Slot          s;
				a_intfc->ReadRecordData(kind);
				a_intfc->ReadRecordData(idx);
				a_intfc->ReadRecordData(s.src);
				a_intfc->ReadRecordData(s.quality);
				a_intfc->ReadRecordData(s.bonus);
				a_intfc->ReadRecordData(len);
				s.name.resize(len);
				if (len) {
					a_intfc->ReadRecordData(s.name.data(), len);
				}
				RE::FormID now = 0;
				if (!a_intfc->ResolveFormID(s.src, now) || idx >= EspIds::kSlots || !g_esp) {
					++lost;
					continue;
				}
				s.src = now;
				s.used = true;
				auto& arr = kind ? g_armo : g_weap;
				arr[idx] = s;
				if (kind ? BindArmor(idx) : BindWeapon(idx)) {
					++bound;
				} else {
					arr[idx] = {};
					++lost;
				}
			}
			spdlog::info("Named items in this save: {}{}", bound, lost ? fmt::format(" ({} whose game item is gone)", lost) : "");
		}
	}

	void Revert(SKSE::SerializationInterface*)
	{
		std::lock_guard lk(g_mtx);
		for (int k = 0; k < EspIds::kSlots; ++k) {
			if (g_weap[k].used) {
				Unbind(false, k);
			}
			if (g_armo[k].used) {
				Unbind(true, k);
			}
			g_weap[k] = {};
			g_armo[k] = {};
		}
	}
}
