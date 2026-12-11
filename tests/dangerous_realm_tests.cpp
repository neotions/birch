#include "../games/birch_demo/dangerous_realm.hpp"
#include "../games/shared/dangerous/dangerous_items.hpp"
#include "../app/held_click.hpp"
#include "../games/shared/dangerous/dangerous_dungeon.hpp"
#include "../games/birch_demo/demo_world_play.hpp"
#include "birch/packed_world.hpp"

#include <chrono>
#include <cmath>
#include <gtest/gtest.h>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;

using Route = std::vector<Vec3>;
const std::array<Route,5> branchRoutes{{
    {{134.5F,44.F,120.5F},{134.5F,44.F,112.5F},{128.5F,44.F,105.5F},{128.5F,50.F,76.5F},{128.5F,50.F,52.5F}},
    {{148.5F,44.F,128.5F},{166.5F,39.F,121.5F},{178.5F,33.F,114.5F},{182.5F,30.F,113.5F},{202.5F,30.F,109.5F}},
    {{144.5F,44.F,142.5F},{156.5F,41.F,157.5F},{170.5F,36.F,171.5F},{177.5F,36.F,177.5F},{177.5F,36.F,193.5F}},
    {{112.5F,44.F,143.5F},{101.5F,37.F,157.5F},{93.5F,30.F,171.5F},{88.5F,28.F,177.5F},{78.5F,28.F,196.5F}},
    {{106.5F,44.F,126.5F},{89.5F,43.F,121.5F},{72.5F,43.F,111.5F},{53.5F,43.F,103.5F}}
}};

bool ready_dangerous(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return play.ready();
}

TEST(DangerousRealm, WaterHasSupportAndBanksEverywhere) {
    const auto scene=dangerous_realm();
    constexpr int side=256,height=96;
    const auto offset=[](int x,int z){return static_cast<std::size_t>((z*side+x)*height);};
    std::vector<MaterialId> cells(static_cast<std::size_t>(side*side*height));
    for(int z=0;z<side;++z)
        for(int x=0;x<side;++x)
            (void)scene->sample_column(x,z,std::span{cells}.subspan(offset(x,z),height));
    const auto cell=[&](int x,int y,int z){
        if(x<0||x>=side||z<0||z>=side||y<0||y>=height) return MaterialId{};
        return cells[offset(x,z)+static_cast<std::size_t>(y)];
    };
    std::size_t wet=0,exposed=0;
    for(int z=0;z<side;++z)
        for(int x=0;x<side;++x)
            for(int y=0;y<height;++y){
                if(!scene->materials()[cell(x,y,z)].liquid) continue;
                ++wet;
                if(cell(x,y-1,z)&&cell(x+1,y,z)&&cell(x-1,y,z)&&cell(x,y,z+1)&&cell(x,y,z-1)) continue;
                if(++exposed<=10U) ADD_FAILURE()<<"Uncontained water at "<<x<<","<<y<<","<<z;
            }
    EXPECT_GT(wet,1000U);
    EXPECT_EQ(exposed,0U);
}

TEST(DangerousRealm, WalkFromSpawnToEveryChestAlongIndependentSpokes) {
    using namespace dangerous_dungeon;
    const WorldDefinition world{dangerous_realm()};
    EXPECT_EQ(world.spawn(),(Vec3{128.5F,44.F,128.5F}*kWorldVoxelSize));
    EXPECT_FALSE(world.show_weather_hud());
    ASSERT_EQ(reliquaries.size(),branchRoutes.size());
    for(std::size_t room=0;room<branchRoutes.size();++room) {
        SCOPED_TRACE(room);
        ColumnRuntimeConfig config;
        config.column_bytes=48U*1024U*1024U;
        WorldPlay play{world,nullptr,config};
        ASSERT_TRUE(ready_dangerous(play));
        const auto walk=[&](Vec3 at){
            SCOPED_TRACE(::testing::Message()<<"toward "<<at.x<<","<<at.y<<","<<at.z);
            const auto delta=[&]{auto d=at-play.position();d.y=0.F;return d;};
            constexpr float stop=.24F;
            for(int n=0;n<1900&&lengthSquared(delta())>stop*stop;++n){
                play.pump();
                play.tick(MotorInput{.direction=normalized(delta())*std::min(1.F,.32F+length(delta()))});
                if(n%16==0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            ASSERT_LE(lengthSquared(delta()),stop*stop)<<"at "<<play.position().x<<","<<play.position().y<<","<<play.position().z;
            EXPECT_NEAR(play.position().y,at.y,.95F);
        };
        for(const auto at:branchRoutes[room]) ASSERT_NO_FATAL_FAILURE(walk(at*kWorldVoxelSize));
        // Approach the interactable from the front, going around its body
        // from the room entry rather than attempting to walk through it.
        const std::array<std::array<Vec3,2>,5> skirts{{
            {{{123.5F,50.F,51.5F},{123.5F,50.F,44.3F}}},
            {{{202.5F,30.F,103.5F},{207.5F,30.F,104.5F}}},
            {{{180.5F,36.F,186.5F},{185.5F,36.F,188.5F}}},
            {{{82.5F,28.F,190.5F},{75.5F,28.F,192.5F}}},
            {{{53.5F,43.F,97.5F},{49.5F,43.F,99.5F}}}
        }};
        for(const auto at:skirts[room]) ASSERT_NO_FATAL_FAILURE(walk(at*kWorldVoxelSize));
        ASSERT_NO_FATAL_FAILURE(walk(reliquaries[room].approach));
    }
}

TEST(DangerousRealm, EntranceBafflesTheDirectSightlineButHasAClearTurn) {
    const WorldDefinition world{dangerous_realm()};
    const auto solid=[&](CellCoord at){return world.materials()[world.material(at)].solid;};
    // At eye height the prior straight exit is a broad wall, not a sign.
    for(int x=124;x<=130;++x)
        for(int y=47;y<=50;++y)
            EXPECT_TRUE(solid({x,y,114})) << x << "," << y;
    // The turn is a traversable passage; the full motor test exercises both legs.
    for(int y=44;y<50;++y)
        EXPECT_FALSE(solid({134,y,114})) << y;
    EXPECT_TRUE(solid({134,43,114}));
    EXPECT_TRUE(solid({128,56,128}));
}

TEST(DangerousRealm, OuterBridgeHasAirBelowAndAUsableDeck) {
    const WorldDefinition world{dangerous_realm()};
    EXPECT_TRUE(world.materials()[world.material({137,33,207})].solid);
    EXPECT_EQ(world.material({137,34,207}),MaterialId{});
    EXPECT_FALSE(world.materials()[world.material({137,27,207})].solid);
}

TEST(DangerousRealm, EachItemHasItsOwnContinuousAnimationAndHotbarSlot) {
    for (std::size_t i = 0; i < dangerousItemSpecs.size(); ++i) {
        const auto kind = static_cast<DangerousItem>(i);
        EXPECT_EQ(DangerousItems::at_slot(firstDangerousItemSlot + i), kind);
        const auto rest = dangerous_item_detail::hand_frame(kind, 0.F);
        const auto use = dangerous_item_detail::hand_frame(kind, .5F);
        const auto end = dangerous_item_detail::hand_frame(kind, 1.F);
        EXPECT_EQ(rest.position, end.position);
        EXPECT_EQ(rest.angles, end.angles);
        EXPECT_NE(rest.position, use.position);
        for (int frame = 1; frame < 120; ++frame) {
            const auto p = static_cast<float>(frame) / 120.F;
            const auto p2 = static_cast<float>(frame + 1) / 120.F;
            EXPECT_LT(lengthSquared(dangerous_item_detail::hand_frame(kind, p).position -
                                   dangerous_item_detail::hand_frame(kind, p2).position), .015F);
        }
    }
}

TEST(DangerousRealm, PackedCaveGiantWindupCommitsOneHitAndLethalDamageUsesNormalFacts) {
    struct Scratch {
        std::filesystem::path path = std::filesystem::current_path() /
            ("dangerous-cave-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())
             + ".birchpack");
        ~Scratch() {
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
        }
    } scratch;
    const WorldDefinition source{dangerous_realm()};
    write_world_pack(scratch.path, source);
    ColumnRuntimeConfig config;
    config.column_bytes = 48U * 1024U * 1024U;
    WorldPlay play{mount_world_pack(scratch.path, source), nullptr, config};
    DangerousEncounters mobs{play};
    const auto wait = [&] {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (!play.ready() && std::chrono::steady_clock::now() < until) {
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return play.ready();
    };
    const auto advance = [&](int ticks) {
        for (int i = 0; i < ticks; ++i) {
            play.tick({});
            mobs.step(play);
        }
    };
    ASSERT_TRUE(wait());
    EXPECT_EQ(play.health(), 100.F);
    const auto targets = mobs.hit_boxes(play);
    ASSERT_EQ(targets.size(), 19U);
    const auto giantTarget = std::ranges::find_if(targets, [&](const HitBox &box) {
        return mobs.name(box.entity) == "Cave Giant";
    });
    ASSERT_NE(giantTarget, targets.end());
    const auto giant = giantTarget->entity;

    // The first group of ticks is a readable windup, not repeated contact damage.
    for(const auto &box:targets)
        if(box.entity!=giant && play.entities().health(box.entity).value_or(0.F)>0.F)
            ASSERT_TRUE(play.change_entity_health(box.entity,-1000.F));
    const auto giantFeet = play.entities().get(giant)->position;
    play.teleport(giantFeet - Vec3{0.F,0.F,5.F} * kWorldVoxelSize);
    ASSERT_TRUE(wait());
    advance(55);
    ASSERT_EQ(play.aggro_target(giant), play.player_handle());
    EXPECT_EQ(play.health(), 100.F);
    advance(36);
    EXPECT_EQ(play.health(), 83.F);
    advance(55);
    EXPECT_EQ(play.health(), 83.F);

    play.teleport(kDangerousSpawn);
    ASSERT_TRUE(wait());
    advance(160);
    EXPECT_EQ(play.health(), 83.F);
    EXPECT_FALSE(play.aggro_target(giant));

    // Falling into open space returns to the shelf without resetting combat stats.
    play.teleport(Vec3{5.5F, 2.F, 5.5F} * kWorldVoxelSize);
    ASSERT_TRUE(wait());
    mobs.step(play);
    ASSERT_TRUE(wait());
    EXPECT_EQ(play.position(), kDangerousSpawn);
    EXPECT_EQ(play.health(), 83.F);

    ASSERT_TRUE(play.change_entity_health(giant, -100.F));
    EXPECT_FALSE(play.change_entity_health(giant, 5.F));
    EXPECT_EQ(mobs.hit_boxes(play).size(), 0U);
    advance(1);
    EXPECT_TRUE(play.entity_dead(giant));
    EXPECT_TRUE(std::ranges::any_of(play.last_tick_facts(), [&](const GameplayFact &fact) {
        const auto *change = std::get_if<AttributeChanged>(&fact);
        return change && change->entity == giant && change->attribute == Attribute::health &&
               change->before == 100.F && change->after == 0.F;
    }));
}


TEST(DangerousRealm, CaveGiantPursuesThenCommitsToADodgeableSwing) {
    using namespace dangerous_dungeon;
    ColumnRuntimeConfig config;
    config.column_bytes = 48U * 1024U * 1024U;
    WorldPlay play{WorldDefinition{dangerous_realm()},nullptr,config};
    DangerousEncounters mobs{play};
    ASSERT_TRUE(ready_dangerous(play));
    const auto boxes = mobs.hit_boxes(play);
    const auto found = std::ranges::find_if(boxes,[&](const HitBox &box) {
        return mobs.name(box.entity) == "Cave Giant";
    });
    ASSERT_NE(found,boxes.end());
    const auto giant = found->entity;
    for (const auto &box : boxes)
        if (box.entity != giant && play.entities().health(box.entity).value_or(0.F)>0.F)
            ASSERT_TRUE(play.change_entity_health(box.entity,-1000.F));
    const auto home = play.entities().get(giant)->position;
    const auto approach = home-Vec3{0.F,0.F,4.F};
    play.teleport(approach);
    ASSERT_TRUE(ready_dangerous(play));
    const auto step = [&] {
        play.tick({});
        mobs.step(play);
    };
    for (unsigned i = 0; i < 112U; ++i)
        step();
    const auto attackPosition = play.entities().get(giant)->position;
    EXPECT_LT(attackPosition.z,home.z-.6F) << "Giant x=" << attackPosition.x << " from " << home.x;
    EXPECT_TRUE(play.aggro_target(giant));
    EXPECT_FLOAT_EQ(play.health(),100.F);
    // Do not stand and tank the wind-up. Move out of the committed arc at
    // the same standoff distance and confirm the giant doesn't auto-track.
    play.teleport(attackPosition+Vec3{2.45F,0.F,0.F});
    ASSERT_TRUE(ready_dangerous(play));
    for (unsigned i = 0; i < 70U; ++i)
        step();
    EXPECT_FLOAT_EQ(play.health(),100.F);
    play.teleport(kDangerousSpawn);
    ASSERT_TRUE(ready_dangerous(play));
    for (unsigned i = 0; i < 550U; ++i)
        step();
    EXPECT_FALSE(play.aggro_target(giant));
    EXPECT_LT(lengthSquared(play.entities().get(giant)->position-home),.16F);
}

TEST(DangerousRealm, LanternShadeTelegraphsAVisibleBoltThatCanMissOrHit) {
    using namespace dangerous_dungeon;
    ColumnRuntimeConfig config;
    config.column_bytes = 48U * 1024U * 1024U;
    WorldPlay play{WorldDefinition{dangerous_realm()}, nullptr, config};
    DangerousEncounters mobs{play};

    const auto wait = [&] {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (!play.ready() && std::chrono::steady_clock::now() < until) {
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return play.ready();
    };
    const auto step = [&] {
        play.tick({});
        mobs.step(play);
    };
    const auto waitForBolt = [&] {
        for (int n = 0; n < 300; ++n) {
            step();
            const auto shots = play.game_projectiles();
            if (!shots.empty())
                return std::optional{shots.front()};
        }
        return std::optional<GameProjectileView>{};
    };
    ASSERT_TRUE(wait());
    const auto health = play.health();
    const auto lantern = std::ranges::find(enemies,Mob::lanternShade,&EnemySpec::kind);
    ASSERT_NE(lantern,enemies.end());
    for(const auto &box:mobs.hit_boxes(play)) {
        const auto *entity=play.entities().get(box.entity);
        if(entity && entity->position!=lantern->feet && play.entities().health(box.entity).value_or(0.F)>0.F)
            ASSERT_TRUE(play.change_entity_health(box.entity,-1000.F));
    }
    const auto approach = lantern->feet - metres(0.F,0.F,6.F);
    play.teleport(approach);
    ASSERT_TRUE(wait());
    for (int n = 0; n < 40; ++n)
        step();
    EXPECT_TRUE(play.game_projectiles().empty()) << "The first impact must not be instant";
    EXPECT_FLOAT_EQ(play.health(), health);
    const auto shot = waitForBolt();
    ASSERT_TRUE(shot);
    ASSERT_TRUE(play.projectile_light(play.eye()));
    EXPECT_EQ(play.projectile_light(play.eye())->position, shot->position);

    play.teleport(approach + Vec3{.90F,0.F,0.F});
    ASSERT_TRUE(wait());
    for (int n = 0; n < 155 && play.entities().alive(shot->entity); ++n)
        step();
    ASSERT_FALSE(play.entities().alive(shot->entity));
    EXPECT_FLOAT_EQ(play.health(), health) << "The bolt must not home after release";

    play.teleport(approach);
    ASSERT_TRUE(wait());
    const auto aimedAtUs = waitForBolt();
    ASSERT_TRUE(aimedAtUs);
    EXPECT_NE(aimedAtUs->entity, shot->entity);
    for (int n = 0; n < 155 && play.entities().alive(aimedAtUs->entity); ++n)
        step();
    EXPECT_FLOAT_EQ(play.health(), health-11.F);
}

TEST(DangerousRealm, NightShadeAuraAndLitCastAreIndependentAndReadable) {
    using namespace dangerous_dungeon;
    ColumnRuntimeConfig config;
    config.column_bytes = 48U * 1024U * 1024U;
    WorldPlay play{WorldDefinition{dangerous_realm()}, nullptr, config};
    DangerousEncounters mobs{play};
    const auto wait = [&] {
        const auto until = std::chrono::steady_clock::now()+std::chrono::seconds(20);
        while (!play.ready() && std::chrono::steady_clock::now() < until) {
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return play.ready();
    };
    const auto step = [&] {
        play.tick({});
        mobs.step(play);
    };
    ASSERT_TRUE(wait());
    const auto &night = enemies.front();
    ASSERT_EQ(night.kind,Mob::shade);
    for (const auto &box : mobs.hit_boxes(play)) {
        const auto *entity = play.entities().get(box.entity);
        if (entity && entity->position != night.feet && play.entities().health(box.entity).value_or(0.F)>0.F)
            ASSERT_TRUE(play.change_entity_health(box.entity,-1000.F));
    }
    // Begin just outside the ring. A cast charges but nothing hurts here yet.
    const auto approach = night.feet+Vec3{2.1F,0.F,0.F};
    play.teleport(approach);
    ASSERT_TRUE(wait());
    const auto base = play.health();
    for (unsigned i = 0; i < 76U; ++i)
        step();
    ASSERT_TRUE(mobs.cast_light(play,play.eye()));
    EXPECT_TRUE(play.game_projectiles().empty());
    EXPECT_FLOAT_EQ(play.health(),base);
    const auto parts = mobs.sample(play);
    EXPECT_EQ(std::ranges::count_if(parts,[&](const DangerousPart &part) {
        return lengthSquared(part.center-night.feet) < 6.F && part.size.x == .017F &&
               part.size.y > .075F && part.color.g > .44F;
    }),2);
    // Enter the visible aura away from the locked bolt trajectory.
    play.teleport(night.feet+Vec3{1.12F,0.F,.65F});
    ASSERT_TRUE(wait());
    for (unsigned i = 0; i < 15U; ++i)
        step();
    EXPECT_FLOAT_EQ(play.health(),base-auraDamage) << "One aura pulse, not one hit per shard";
    for (unsigned i = 0; i < 50U && play.game_projectiles().empty(); ++i)
        step();
    ASSERT_EQ(play.game_projectiles().size(),1U) << "Aura must not consume the cast cooldown";
    const auto shot = play.game_projectiles().front();
    ASSERT_TRUE(play.projectile_light(play.eye()));
    EXPECT_EQ(play.projectile_light(play.eye())->position,shot.position);
    play.teleport(approach+Vec3{0.F,0.F,.85F});
    ASSERT_TRUE(wait());
    for (unsigned i = 0; i < 165U && play.entities().alive(shot.entity); ++i)
        step();
    EXPECT_FALSE(play.entities().alive(shot.entity));
    EXPECT_FLOAT_EQ(play.health(),base-auraDamage) << "The locked shot must not follow a dodge";
}

TEST(DangerousRealm, FiveChestsRequireTheirOwnGroupsAndAwardExactlyOnePage) {
    using namespace dangerous_dungeon;
    const WorldDefinition source{dangerous_realm()};
    ASSERT_EQ(reliquaries.size(),5U);
    ASSERT_EQ(enemies.size(),17U);
    ColumnRuntimeConfig cfg;
    cfg.column_bytes=48U*1024U*1024U;

    const auto verify=[&](std::span<const std::size_t> order) {
        WorldPlay play{source,nullptr,cfg};
        DangerousEncounters mobs{play};
        ASSERT_TRUE(ready_dangerous(play));
        const auto live=mobs.hit_boxes(play);
        ASSERT_EQ(live.size(),19U);
        std::array<EntityHandle,enemies.size()> handles{};
        for(std::size_t i=0;i<enemies.size();++i){
            const auto at=std::ranges::find_if(live,[&](const HitBox &box){
                const auto *entity=play.entities().get(box.entity);
                return entity && entity->position==enemies[i].feet;
            });
            ASSERT_NE(at,live.end());
            handles[i]=at->entity;
            EXPECT_EQ(mobs.name(at->entity),profile(enemies[i].kind).name);
        }

        const auto objective=[&]{return play.objectives().get(mobs.page_objective());};
        ASSERT_NE(objective(),nullptr);
        ASSERT_TRUE(objective()->marker);
        EXPECT_TRUE(objective()->marker->caption.starts_with("0/5 pages"));

        const auto press=[&](Vec3 at,std::string_view name){
            play.pump();
            const auto aim=at-play.eye();
            const auto hover=play.hover(play.eye(),aim);
            ASSERT_TRUE(hover) << name;
            ASSERT_EQ(hover->name,name);
            play.tick({},aim);
            play.tick({});
            play.pump();
        };
        const auto go=[&](std::size_t room){
            play.teleport(reliquaries[room].approach);
            ASSERT_TRUE(ready_dangerous(play));
        };
        const auto open=[&](std::size_t room){
            ASSERT_NO_FATAL_FAILURE(go(room));
            ASSERT_NO_FATAL_FAILURE(press(chest_center(room),"Page reliquary"));
        };
        const auto leafCount=[&]{return std::ranges::count_if(play.figures(),[](const WorldFigure &f){
            return f.name.starts_with("Hollow Book Page ");
        });};
        const auto kill=[&](std::size_t i){
            ASSERT_TRUE(play.change_entity_health(handles[i],-profile(enemies[i].kind).health));
        };

        unsigned picked=0;
        for(const auto room:order){
            const auto &chest=reliquaries[room];
            SCOPED_TRACE(chest.roomName);
            ASSERT_GE(chest.guardCount,3U);
            ASSERT_NO_FATAL_FAILURE(open(room));
            EXPECT_EQ(leafCount(),0);
            for(std::size_t i=0;i+1<chest.guardCount;++i)
                ASSERT_NO_FATAL_FAILURE(kill(chest.firstGuard+i));
            ASSERT_NO_FATAL_FAILURE(open(room));
            EXPECT_EQ(leafCount(),0) << "A chest must stay locked with even one of its guards alive";
            ASSERT_NO_FATAL_FAILURE(kill(chest.firstGuard+chest.guardCount-1));
            // In the single-room cases all other groups stay alive. Try every
            // other chest before opening this one to test the full gate matrix.
            if(order.size()==1U) for(std::size_t other=0;other<reliquaries.size();++other){
                if(other==room) continue;
                ASSERT_NO_FATAL_FAILURE(open(other));
                EXPECT_EQ(leafCount(),0) << "Unlocked another room's chest";
            }
            ASSERT_NO_FATAL_FAILURE(open(room));
            ASSERT_EQ(leafCount(),1);
            EXPECT_EQ(mobs.page_count(),picked) << "Opening the chest is not collecting the item";
            EXPECT_EQ(objective()->state,ObjectiveState::active);
            ASSERT_NO_FATAL_FAILURE(press(page_in_chest(room),bookLeaves[room].name));
            ++picked;
            EXPECT_EQ(mobs.page_count(),picked);
            EXPECT_EQ(leafCount(),0);
            ASSERT_NO_FATAL_FAILURE(open(room));
            EXPECT_EQ(leafCount(),0) << "Already collected page respawned";
        }
        EXPECT_EQ(objective()->state,picked==5U ? ObjectiveState::completed : ObjectiveState::active);
        EXPECT_EQ(objective()->marker.has_value(),picked!=5U);
    };

    for(std::size_t room=0;room<reliquaries.size();++room)
        ASSERT_NO_FATAL_FAILURE(verify(std::span{&room,1U}));
    constexpr std::array<std::size_t,5> nonLinear{4,1,3,0,2};
    ASSERT_NO_FATAL_FAILURE(verify(nonLinear));
}

TEST(DangerousRealm, LookingAtPlantsReturnsTheirLiveEntityWithoutAnInteractionPrompt) {
    const auto scene=dangerous_realm();
    const WorldDefinition source{scene};
    struct Scratch {
        std::filesystem::path path=std::filesystem::current_path()/
            ("dangerous-plant-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".birchpack");
        ~Scratch(){std::error_code ignored;std::filesystem::remove(path,ignored);}
    } scratch;
    write_world_pack(scratch.path,source);
    ColumnRuntimeConfig config;
    config.column_bytes=48U*1024U*1024U;
    WorldPlay play{mount_world_pack(scratch.path,source),nullptr,config};
    ASSERT_TRUE(ready_dangerous(play));
    ASSERT_EQ(scene->residents().size(),10U);
    const auto check=[&](Vec3 eye,Vec3 point,std::string_view name,EntityHandle handle){
        const auto result=play.hover(eye,point-eye);
        if(!result || result->name!=name || result->entity!=handle || !result->detail.empty()) return false;
        const auto *entity=play.entities().get(handle);
        return entity && (entity->tags & kWorldPlantTag)!=0U;
    };
    constexpr std::array offsets{Vec3{1.5F,0.F,0.F},Vec3{-1.5F,0.F,0.F},Vec3{0.F,0.F,1.5F},Vec3{0.F,0.F,-1.5F}};
    for(const auto &plant:scene->residents()){
        SCOPED_TRACE(plant.name);
        const auto feet=Vec3{static_cast<float>(plant.home.x)+.5F,static_cast<float>(plant.home.y),
                             static_cast<float>(plant.home.z)+.5F}*kWorldVoxelSize;
        // Put the real camera within inspect range. Query the actual figure
        // and compare the returned handle, not just a label or a type tag.
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);
        while(!play.terrain().resident(columnOf(plant.home)) && std::chrono::steady_clock::now()<deadline){
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        play.pump();
        ASSERT_TRUE(ready_dangerous(play));
        const auto figure=std::ranges::find_if(play.figures(),[&](const WorldFigure &f){
            const auto *entity=f.entity ? play.entities().get(*f.entity) : nullptr;
            return f.name==plant.name && entity && entity->position==feet;
        });
        ASSERT_NE(figure,play.figures().end());
        const auto point=(figure->bounds.min+figure->bounds.max)*.5F;
        ASSERT_TRUE(figure->entity);
        EXPECT_TRUE(std::ranges::any_of(offsets,[&](Vec3 dir){
            return check(point+dir+Vec3{0.F,.34F,0.F},point,plant.name,*figure->entity);
        }));
    }

    // Big canopy geometry is inspectable through the packed terrain's
    // voxel-to-root map, rather than a second invisible model or large box.
    constexpr std::array roots{CellCoord{156,36,184},CellCoord{169,36,213},
                               CellCoord{188,36,217},CellCoord{196,36,184}};
    for(auto root:roots){
        const auto gx=static_cast<float>(root.x)+.5F,gz=static_cast<float>(root.z)+.5F;

        play.pump();
        ASSERT_TRUE(ready_dangerous(play));
        const auto plants=play.wild_plants(columnOf(root));
        const auto found=std::ranges::find_if(plants,[&](const WorldPlant &plant){
            return plant.definition.root.x==root.x && plant.definition.root.z==root.z;
        });
        ASSERT_NE(found,plants.end())<<"missing packed tree "<<root.x<<","<<root.z;
        const auto target=Vec3{gx,static_cast<float>(found->definition.root.y)+3.5F,gz}*kWorldVoxelSize;
        EXPECT_TRUE(std::ranges::any_of(offsets,[&](Vec3 dir){
            return check(target+dir*1.6F,target,"Amber Tree",found->handle);
        }))<<"tree "<<root.x<<","<<root.z;
    }
}

TEST(DangerousRealm, SwordUsesLiveAimWhenTheBladeCrossesTheReticle) {
    using namespace dangerous_item_detail;
    const DangerousHeldPose pose{DangerousItem::sword, {}, hand_frame(DangerousItem::sword,swordImpactPhase)};
    const auto contact = pose.transform(swordContactLocal);
    EXPECT_NEAR(contact.x,0.F,.001F);
    EXPECT_NEAR(contact.y,0.F,.001F);
    EXPECT_GT(contact.z,.3F);
    ColumnRuntimeConfig config;
    config.column_bytes = 48U * 1024U * 1024U;
    WorldPlay play{WorldDefinition{dangerous_realm()},nullptr,config};
    ASSERT_TRUE(ready_dangerous(play));
    constexpr Vec3 forward{0.F,0.F,1.F};
    const auto p = play.eye()+forward*2.F;
    const auto mob = play.spawn_mortal_entity(p,{0.F,100.F,100.F});
    ASSERT_TRUE(mob);
    constexpr Vec3 half{.32F,.40F,.32F};
    const std::array boxes{HitBox{*mob,0U,{p-half,p+half}}};
    DangerousItems items{play,play.eye()+Vec3{1.4F,0.F,1.12F},[&] {return std::span{boxes};}};
    // Put the sword directly in front of the player's F ray, not the target
    // through walls or from a fabricated ItemUsed event.
    const auto sword = play.spawn_world_item(dangerous_item_spec(DangerousItem::sword).id,
                                             play.eye()+forward*.95F);
    ASSERT_TRUE(sword);
    play.pump();
    ASSERT_TRUE(play.hover(play.eye(),forward));
    ASSERT_EQ(play.hover(play.eye(),forward)->name,"Sword");
    play.tick({},forward);
    ASSERT_TRUE(play.set_equipped_world_item(*sword));
    const auto start = play.time();
    constexpr Vec3 wrong{1.F,0.F,0.F};
    items.set_sword_aim(wrong);
    play.tick({}, {}, ItemUseRequest{*sword,wrong});
    items.set_sword_aim(forward);
    for (GrowthTick i = 1; i < swordWindupTicks-1; ++i)
        play.tick({});
    ASSERT_TRUE(play.item_cast());
    EXPECT_EQ(play.item_cast()->completes,start+swordWindupTicks);
    EXPECT_EQ(play.entities().health(*mob),100.F);
    play.tick({});
    EXPECT_FALSE(play.item_cast());
    EXPECT_EQ(play.entities().health(*mob),64.F);
    play.tick({}); // The confirmed-hit HUD sees facts at the next dispatch.
    EXPECT_TRUE(play.last_player_hit_tick());
}

TEST(DangerousRealm, BowRequiresReleaseAndFiresAnUnlitArrowThroughTheSharedHitPipeline) {
    using namespace dangerous_item_detail;
    ColumnRuntimeConfig config;
    config.column_bytes = 48U * 1024U * 1024U;
    WorldPlay play{WorldDefinition{dangerous_realm()},nullptr,config};
    ASSERT_TRUE(ready_dangerous(play));
    constexpr Vec3 ahead{0.F,0.F,1.F};
    const auto startEye = play.eye();
    const auto targetPosition = startEye+ahead*2.9F;
    const auto target = play.spawn_mortal_entity(targetPosition,{0.F,100.F,100.F});
    ASSERT_TRUE(target);
    constexpr Vec3 half{.38F,.38F,.38F};
    const std::array boxes{HitBox{*target,0U,{targetPosition-half,targetPosition+half}}};
    // The bow is the next starter pickup and does not move existing items.
    constexpr std::size_t slot = firstDangerousItemSlot + static_cast<std::size_t>(DangerousItem::bow);
    const auto pickup = startEye+ahead*.95F;
    DangerousItems items{play,pickup-Vec3{2.1F,0.F,0.F},[&] {return std::span{boxes};}};
    play.pump();
    ASSERT_TRUE(play.hover(play.eye(),ahead));
    ASSERT_EQ(play.hover(play.eye(),ahead)->name,"Bow");
    play.tick({},ahead);
    const auto use = items.request(play,slot);
    ASSERT_TRUE(use);
    ASSERT_TRUE(play.set_equipped_world_item(use->item));
    auto shot = *use;
    shot.aim = ahead;
    play.tick({}, {}, shot); // Discrete activation (e.g. a hotbar click) cannot draw.
    EXPECT_FALSE(play.item_cast());
    play.tick({}, {}, ItemUseRequest{shot.item, ahead, WorldItemAction::secondary});
    EXPECT_FALSE(play.item_cast()); // Contextual interact cannot bypass the draw.
    birch::app::HeldPrimaryClick click;
    shot.phase = ItemInputPhase::press;
    click.press(play, shot);
    play.tick({}, {}, shot);
    const auto early = click.release(ahead);
    ASSERT_TRUE(early);
    play.tick({}, {}, early);
    EXPECT_FALSE(play.item_cast());
    EXPECT_TRUE(play.game_projectiles().empty());
    play.tick({}, {}, early); // An unmatched release cannot fire.
    EXPECT_TRUE(play.game_projectiles().empty());

    play.tick({}, {}, shot);
    for (GrowthTick t = 1; t < 24; ++t)
        play.tick({});
    ASSERT_TRUE(play.item_cast());
    ASSERT_TRUE(items.held(play,slot));
    EXPECT_GT(items.held(play,slot)->bowDraw,.28F);
    EXPECT_TRUE(items.held(play,slot)->bowNocked);
    EXPECT_TRUE(play.game_projectiles().empty());
    ASSERT_TRUE(play.set_equipped_world_item({}));
    for (GrowthTick t = 0; t < bowDrawTicks; ++t)
        play.tick({});
    EXPECT_TRUE(play.game_projectiles().empty());

    ASSERT_TRUE(play.set_equipped_world_item(use->item));
    const auto begin = play.time();
    shot.aim = Vec3{1.F,0.F,0.F}; // The arrow must use the later release aim.
    click.press(play, shot);
    play.tick({}, {}, shot);
    for (GrowthTick t = 1; t < bowDrawTicks + 75; ++t) {
        EXPECT_FALSE(click.repeat(play, ahead));
        play.tick({});
    }
    ASSERT_TRUE(play.item_cast());
    EXPECT_EQ(play.item_cast()->completes,begin+bowDrawTicks);
    EXPECT_TRUE(play.game_projectiles().empty());
    EXPECT_GT(items.held(play,slot)->bowDraw,.99F);

    play.cancel_item_release(); // Focus/capture loss must not act like release.
    play.tick({}, {}, click.release(ahead));
    EXPECT_TRUE(play.game_projectiles().empty());
    click.press(play, shot);
    play.tick({}, {}, shot);
    for (GrowthTick t = 1; t < bowDrawTicks; ++t)
        play.tick({});
    const auto released = click.release(ahead);
    ASSERT_TRUE(released);
    play.tick({}, {}, released);
    ASSERT_EQ(play.game_projectiles().size(),1U);
    EXPECT_FALSE(items.held(play,slot)->bowNocked);
    EXPECT_EQ(play.game_projectiles().front().visualTag,arrowVisual);
    EXPECT_FLOAT_EQ(play.game_projectiles().front().velocity.z,19.F);
    EXPECT_FALSE(play.projectile_light(play.eye()));
    play.tick({}, {}, released); // Duplicate release must not spawn a second shot.
    ASSERT_EQ(play.game_projectiles().size(),1U);
    EXPECT_LT(play.game_projectiles().front().velocity.y,0.F);
    for (int i = 0; i < 50; ++i)
        play.tick({});
    EXPECT_EQ(play.entities().health(*target),82.F);
    EXPECT_TRUE(play.last_player_hit_tick());
}

TEST(DangerousRealm, WandHasInterruptibleCastThenATunedLitProjectile) {
    WorldDefinition world{dangerous_realm()};
    EXPECT_FALSE(world.show_weather_hud());
    ColumnRuntimeConfig config;
    config.column_bytes = 48U * 1024U * 1024U;
    WorldPlay play{std::move(world), nullptr, config};
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (!play.ready() && std::chrono::steady_clock::now() < until) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(play.ready());
    const Vec3 forward{0.F, 0.F, 1.F};
    const Vec3 targetPosition = play.eye() + forward * 3.2F;
    const auto target = play.spawn_mortal_entity(targetPosition, {0.F, 100.F, 100.F});
    ASSERT_TRUE(target);
    const Vec3 half{.4F, .4F, .4F};
    const std::array boxes{HitBox{*target, 0U, {targetPosition - half, targetPosition + half}}};
    DangerousItems items{play, play.eye() + Vec3{1.4F, 0.F, 1.12F}, [&] { return std::span{boxes}; }};
    play.pump(); // Publish the pickup in the same figure snapshot used by F.
    ASSERT_TRUE(play.hover(play.eye(), forward));
    ASSERT_EQ(play.hover(play.eye(), forward)->name, "Wand");
    play.tick({}, forward);
    const auto owned = play.world_item_request("danger_wand");
    ASSERT_TRUE(owned);
    ASSERT_TRUE(play.set_equipped_world_item(owned->item));
    const ItemUseRequest request{owned->item, forward};
    play.enable_sound(17);
    const auto drainReleases = [&] {
        int releases = 0;
        while (const auto cue = play.sound_facts()->pop())
            releases += cue->cue == SoundCue::gameAction1;
        return releases;
    };
    play.tick({}, {}, request);
    ASSERT_TRUE(play.item_cast());
    EXPECT_TRUE(play.game_projectiles().empty());
    EXPECT_FALSE(play.projectile_light(play.eye()));
    ASSERT_TRUE(play.set_equipped_world_item({}));
    for (GrowthTick i = 0; i <= dangerous_item_detail::wandCastTicks; ++i) play.tick({});
    EXPECT_EQ(drainReleases(), 0) << "Cancelled casts are silent";
    EXPECT_TRUE(play.game_projectiles().empty());
    EXPECT_EQ(play.entities().health(*target), 100.F);

    ASSERT_TRUE(play.set_equipped_world_item(owned->item));
    const auto started = play.time();
    const auto glow = [&](float subTick = 0.F) {
        return items.held(play, firstDangerousItemSlot, subTick).value().glow;
    };
    EXPECT_FLOAT_EQ(glow(), 0.F);
    play.tick({}, {}, request);
    for (GrowthTick i = 1; i < dangerous_item_detail::wandCastTicks / 2; ++i) play.tick({});
    EXPECT_NEAR(glow(), .5F, .001F);
    EXPECT_GT(glow(.5F), glow()); // Adjacent renders need not wait for another simulation tick.
    for (GrowthTick i = dangerous_item_detail::wandCastTicks / 2;
         i < dangerous_item_detail::wandCastTicks - 1; ++i) play.tick({});
    EXPECT_GT(glow(), .98F);
    ASSERT_TRUE(play.item_cast());
    EXPECT_EQ(play.item_cast()->completes, started + 40);
    EXPECT_TRUE(play.game_projectiles().empty());
    play.tick({});
    EXPECT_FALSE(play.item_cast());
    ASSERT_EQ(play.game_projectiles().size(), 1U);
    EXPECT_EQ(drainReleases(), 1) << "A use cue starts on the release tick";
    EXPECT_FLOAT_EQ(glow(), 1.F); // No dip or jump as the windup hands off to the release.
    const auto first = play.game_projectiles().front().position;
    EXPECT_FLOAT_EQ(play.game_projectiles().front().velocity.z,27.5F);
    play.tick({});
    ASSERT_TRUE(play.projectile_light(play.eye()));
    EXPECT_GT(play.projectile_light(play.eye())->position.z, first.z);
    EXPECT_EQ(play.entities().health(*target), 100.F);
    EXPECT_LT(glow(), 1.F);
    EXPECT_GT(glow(), .9F);
    for (GrowthTick i = 1; i < dangerous_item_detail::wandGlowFadeTicks / 2; ++i) play.tick({});
    EXPECT_NEAR(glow(), .5F, .001F);
    for (GrowthTick i = dangerous_item_detail::wandGlowFadeTicks / 2;
         i < dangerous_item_detail::wandGlowFadeTicks; ++i) play.tick({});
    EXPECT_FLOAT_EQ(glow(), 0.F);
    for (int i = 0; i < 40; ++i) play.tick({});
    EXPECT_EQ(play.entities().health(*target), 88.F);
    EXPECT_TRUE(play.last_player_hit_tick());
    EXPECT_TRUE(play.game_projectiles().empty());
    EXPECT_FALSE(play.projectile_light(play.eye()));

    const auto confirmed = play.last_player_hit_tick();
    for (int i = 0; i < 65; ++i) play.tick({});
    play.tick({}, {}, ItemUseRequest{owned->item, Vec3{0.F, -1.F, 0.F}});
    for (int i = 0; i < 75; ++i) play.tick({});
    EXPECT_EQ(play.entities().health(*target), 88.F);
    EXPECT_EQ(play.last_player_hit_tick(), confirmed);
    EXPECT_EQ(drainReleases(), 1) << "A missed shot still makes a release cue";
    EXPECT_FALSE(play.projectile_light(play.eye()));

    // Exercise the native hold latch through the same world tick used by the game.
    for (int i = 0; i < 70; ++i) play.tick({});
    birch::app::HeldPrimaryClick click;
    click.press(play, request);
    int casts = 0;
    int normalHits = 0, criticalHits = 0;
    const auto drainHitFeedback = [&] {
        while (const auto cue = play.sound_facts()->pop()) {
            normalHits += cue->cue == SoundCue::hitConfirm;
            criticalHits += cue->cue == SoundCue::hitCritical;
        }
    };
    for (int i = 0; i < 165; ++i) {
        play.tick({}, {}, click.repeat(play, forward));
        drainHitFeedback();
        for (const auto &fact : play.last_tick_facts())
            if (const auto *used = std::get_if<ItemUsed>(&fact); used && used->item == owned->item)
                ++casts;
    }
    EXPECT_EQ(casts, 2); // 40-tick cast plus 58-tick cooldown, never frame rate.
    click.clear();
    for (int i = 0; i < 100; ++i) {
        EXPECT_FALSE(click.repeat(play, forward));
        play.tick({}, {}, click.repeat(play, forward));
    }
    drainHitFeedback();
    EXPECT_EQ(normalHits, 1);
    EXPECT_EQ(criticalHits, 1);
    EXPECT_EQ(play.last_player_hit_proc(), HitProc::critical);
    EXPECT_EQ(play.entities().health(*target), 58.F); // 88 - 12 - 18; the miss consumed no roll.
    click.press(play, request);
    ASSERT_TRUE(play.set_equipped_world_item({}));
    EXPECT_FALSE(click.repeat(play, forward));
    ASSERT_TRUE(play.set_equipped_world_item(owned->item));
    EXPECT_FALSE(click.repeat(play, forward));
    EXPECT_FALSE(dangerous_item_detail::definition(DangerousItem::torch).repeatPrimary);
}
} // namespace
