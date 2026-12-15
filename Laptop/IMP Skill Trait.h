#ifndef __IMP_SKILL_TRAIT__H_
#define __IMP_SKILL_TRAIT__H_

#include "Types.h"

void EnterIMPSkillTrait( void );
void RenderIMPSkillTrait( void );
void ExitIMPSkillTrait( void );
void HandleIMPSkillTrait( void );

// other set for new traits - SANDRO
enum
{
	// major traits
	IMP_SKILL_TRAITS_NEW_AUTO_WEAPONS,
	IMP_SKILL_TRAITS_NEW_HEAVY_WEAPONS,
	IMP_SKILL_TRAITS_NEW_PROF_SNIPER,
	IMP_SKILL_TRAITS_NEW_RANGER,
	IMP_SKILL_TRAITS_NEW_GUNSLINGER,
	IMP_SKILL_TRAITS_NEW_MARTIAL_ARTS,
	IMP_SKILL_TRAITS_NEW_SQUADLEADER,
	IMP_SKILL_TRAITS_NEW_TECHNICIAN,
	IMP_SKILL_TRAITS_NEW_DOCTOR,
	IMP_SKILL_TRAITS_NEW_COVERT,
	IMP_SKILL_TRAITS_NEW_MAJOR_NONE,
	IMP_SKILL_TRAITS_NEW_NUMBER_MAJOR_SKILLS,
};

INT8	CountNumSkillTraitsSelected( BOOLEAN fIncludeNoneSkill );
INT32	DoesPlayerHaveExtraAttibutePointsToDistributeBasedOnSkillSelection();

void AddSelectedSkillsToSkillsList();

INT32 StrengthRequiredDueToMajorSkills( void );
INT32 AgilityRequiredDueToMajorSkills( void );
INT32 DexterityRequiredDueToMajorSkills( void );
INT32 HealthRequiredDueToMajorSkills( void );
INT32 LeadershipRequiredDueToMajorSkills( void );
INT32 WisdomRequiredDueToMajorSkills( void );
INT32 MarksmanshipRequiredDueToMajorSkills( void );
INT32 MechanicalRequiredDueToMajorSkills( void );
INT32 MedicalRequiredDueToMajorSkills( void );
INT32 ExplosivesRequiredDueToMajorSkills( void );

#endif
