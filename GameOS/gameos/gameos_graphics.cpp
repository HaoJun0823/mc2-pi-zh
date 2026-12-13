#include <vector>
#include <map>
#include <algorithm>
#include <string>
#include <cstdlib>
#include <set>
#include <SDL2/SDL_ttf.h>

#include "gameos.hpp"
#include "font3d.hpp"
#include "gos_font.h"

#ifdef LINUX_BUILD
#include <cstdarg>
#endif

#include "platform_stdlib.h"
#include "platform_str.h"

#include "utils/shader_builder.h"
#include "utils/gl_utils.h"
#include "utils/logging.h"
#include "utils/Image.h"
#include "utils/vec.h"
#include "utils/stereo.h"
#include "utils/string_utils.h"
#include "utils/timing.h"
#include "gos_render.h"
#include "gos_ar.h"
#include "gos_xr.h"
#include "utils/vr_eye.h"
#include "utils/screen_fit.h"

graphics::RenderWindowHandle g_win_h;

class gosRenderer;
class gosFont;

static const DWORD INVALID_TEXTURE_ID = 0;

static gosRenderer* g_gos_renderer = NULL;

// GL draw calls and triangles since the last gos_TakeRenderStats() (-bench)
static uint32_t g_stat_draws = 0;
static uint32_t g_stat_tris = 0;

static void countDraw(GLenum pt, GLsizei count)
{
    ++g_stat_draws;
    if(pt == GL_TRIANGLES)
        g_stat_tris += (uint32_t)count / 3;
}

void gos_TakeRenderStats(uint32_t* draws, uint32_t* tris)
{
    *draws = g_stat_draws;
    *tris = g_stat_tris;
    g_stat_draws = g_stat_tris = 0;
}

// #version line (plus extensions / default precisions) prepended to every
// shader; picked in gos_CreateRenderer() from the context's GLSL version.
static std::string g_shader_header = "#version 420\n";

gosRenderer* gos_GetRenderer() {
    return g_gos_renderer;
}

struct gosTextureInfo {
    int width_;
    int height_;
    gos_TextureFormat format_;
};

////////////////////////////////////////////////////////////////////////////////
class gosBuffer {
	friend class gosRenderer;
public:
	GLuint buffer_;
	int element_size_;
	uint32_t count_;
	gosBUFFER_TYPE type_;
	gosBUFFER_USAGE usage_;
};

GLenum getGLVertexAttribType(gosVERTEX_ATTRIB_TYPE type) {
	GLenum t = -1;
	switch (type)
	{
	case gosVERTEX_ATTRIB_TYPE::BYTE: return GL_BYTE;
	case gosVERTEX_ATTRIB_TYPE::UNSIGNED_BYTE: return GL_UNSIGNED_BYTE;
	case gosVERTEX_ATTRIB_TYPE::SHORT: return GL_SHORT;
	case gosVERTEX_ATTRIB_TYPE::UNSIGNED_SHORT: return GL_UNSIGNED_SHORT;
	case gosVERTEX_ATTRIB_TYPE::INT: return GL_INT;
	case gosVERTEX_ATTRIB_TYPE::UNSIGNED_INT: return GL_UNSIGNED_INT;
	case gosVERTEX_ATTRIB_TYPE::FLOAT: return GL_FLOAT;
	default:
		gosASSERT(0 && "unknows vertex attrib type");
	}

	return t;
};

////////////////////////////////////////////////////////////////////////////////
class gosVertexDeclaration {
	friend class gosRenderer;

	gosVERTEX_FORMAT_RECORD* vf_;
	uint32_t count_;

	gosVertexDeclaration() :vf_(0), count_(0) {}
public:

	static gosVertexDeclaration* create(gosVERTEX_FORMAT_RECORD* vf, int count)
	{
		gosVertexDeclaration* vdecl = new gosVertexDeclaration();
		if (!vdecl)
			return nullptr;

		vdecl->vf_ = new gosVERTEX_FORMAT_RECORD[count];
		memcpy(vdecl->vf_, vf, count * sizeof(gosVERTEX_FORMAT_RECORD));
		vdecl->count_ = count;

		return vdecl;
	}

	static void destroy(gosVertexDeclaration* vdecl)
	{
		delete[] vdecl->vf_;
		vdecl->count_ = -1;
		vdecl->vf_ = nullptr;
		delete vdecl;
	}

	void apply() {

		for (uint32_t i = 0; i < count_; ++i) {

			gosVERTEX_FORMAT_RECORD* rec = vf_ + i;

			GLuint type = getGLVertexAttribType(rec->type);

			glEnableVertexAttribArray(rec->index);
			glVertexAttribPointer(rec->index, rec->num_components, type, rec->normalized ? GL_TRUE : GL_FALSE, rec->stride, BUFFER_OFFSET(rec->offset));
		}
	}

	void end() {

		for (uint32_t i = 0; i < count_; ++i) {
			gosVERTEX_FORMAT_RECORD* rec = vf_ + i;
			glDisableVertexAttribArray(rec->index);
		}
	}

};

class gosMaterialVariationHelper;
class gosMaterialVariation {
        friend class gosMaterialVariationHelper;
        char* defines_;
        char* unique_name_suffix_;

    public:
        gosMaterialVariation():defines_(nullptr), unique_name_suffix_(nullptr) {}
        const char* getDefinesString() const { return defines_; }
        const char* getUniqueSuffix() const { return unique_name_suffix_; }

        ~gosMaterialVariation()
        {
            delete[] defines_;
            delete[] unique_name_suffix_;
        }
};

class gosMaterialVariationHelper {
        std::vector<std::string> defines;
    public:

        void addDefine(const char* define)
        {
            defines.push_back(std::string(define));
        }

        void addDefines(const char** define)
        {
            gosASSERT(define);
            while(*define)
            {
                defines.push_back(std::string(*define));
                define++;
            }
        }

        void addDefines(const std::vector<std::string>& define)
        {
            defines.insert(defines.end(), define.begin(), define.end());
        }

        void getMaterialVariation(gosMaterialVariation& variation)
        {
            std::string defines_str = g_shader_header;
            std::string unique_suffix_str = "#";
            for(auto d : defines)
            {
                defines_str.append("#define ");
                defines_str.append(d);
                defines_str.append(" = 1\n");

                unique_suffix_str.append(d);
                unique_suffix_str.append("#");
            }
            defines_str.append("\n");

            if(variation.defines_)
                delete[] variation.defines_;

            if(variation.unique_name_suffix_)
                delete[] variation.unique_name_suffix_;

            size_t size = defines_str.size() + 1;
            variation.defines_ = new char[size];
            memcpy(variation.defines_, defines_str.c_str(), size);
            variation.defines_[size-1]='\0';

            size = unique_suffix_str.size() + 1;
            variation.unique_name_suffix_ = new char[size];
            memcpy(variation.unique_name_suffix_, unique_suffix_str.c_str(), size);
            variation.unique_name_suffix_[size-1]='\0';
        }
};

enum class gosGLOBAL_SHADER_FLAGS : unsigned int
{
    ALPHA_TEST = 0
    // etc.
};

#define SHADER_FLAG_INDEX_TO_MASK(x) (1 << ((uint32_t)x))
#define SHADER_FLAG_MASK_TO_INDEX(x) (ffs(x)-1) // use __popcnt etc for windows, and move to platform_*.h

static const char* const g_shader_flags[] = {
    "ALPHA_TEST"
};


class gosRenderMaterial {

		static const std::string s_mvp;
		static const std::string s_fog_color;
    public:
        static gosRenderMaterial* load(const char* shader, const gosMaterialVariation& mvar) {
            gosASSERT(shader);
            gosRenderMaterial* pmat = new gosRenderMaterial();
            char vs[256];
            char ps[256];
            StringFormat(vs, 255, "shaders/%s.vert", shader);
            StringFormat(ps, 255, "shaders/%s.frag", shader);

            std::string sh_name = shader;
            sh_name.append(mvar.getUniqueSuffix());

            pmat->program_ = glsl_program::makeProgram(sh_name.c_str(), vs, ps, mvar.getDefinesString());
            if(!pmat->program_) {
                SPEW(("SHADERS", "Failed to create %s material\n", shader));
                delete pmat;
                return NULL;
            }
            
            pmat->name_ = new char[strlen(shader) + 1];
            strcpy(pmat->name_, shader);

            pmat->onLoad();

            return pmat;
        }


        void onLoad() {
            gosASSERT(program_);

            pos_loc = program_->getAttribLocation("pos");
            color_loc = program_->getAttribLocation("color");
            spec_color_and_fog_loc = program_->getAttribLocation("fog");
            texcoord_loc = program_->getAttribLocation("texcoord");
        }

        static void destroy(gosRenderMaterial* pmat) {
            gosASSERT(pmat);
            if(pmat->program_) {
                glsl_program::deleteProgram(pmat->name_);
                pmat->program_ = 0;
            }

            delete[] pmat->name_;
            pmat->name_ = 0;
        }

        void checkReload()
        {
            if(program_) {
                if(program_->needsReload()) {
                    if(program_->reload())
                        onLoad();
                }
            }
        }

        // base: byte offset of the first vertex in the bound buffer
        void applyVertexDeclaration(size_t base = 0) {

            const int stride = sizeof(gos_VERTEX);

            // gos_VERTEX structure
	        //float x,y;
	        //float z;
	        //float rhw;
	        //DWORD argb;
	        //DWORD frgb;
	        //float u,v;

            gosASSERT(pos_loc >= 0);
            glEnableVertexAttribArray(pos_loc);
            glVertexAttribPointer(pos_loc, 4, GL_FLOAT, GL_FALSE, stride, BUFFER_OFFSET(base));

            if(color_loc != -1) {
                glEnableVertexAttribArray(color_loc);
                glVertexAttribPointer(color_loc, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride,
                        BUFFER_OFFSET(base + 4*sizeof(float)));
            }

            if(spec_color_and_fog_loc != -1) {
                glEnableVertexAttribArray(spec_color_and_fog_loc);
                glVertexAttribPointer(spec_color_and_fog_loc, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride,
                        BUFFER_OFFSET(base + 4*sizeof(float) + sizeof(uint32_t)));
            }

            if(texcoord_loc != -1) {
                glEnableVertexAttribArray(texcoord_loc);
                glVertexAttribPointer(texcoord_loc, 2, GL_FLOAT, GL_FALSE, stride,
                        BUFFER_OFFSET(base + 4*sizeof(float) + 2*sizeof(uint32_t)));
            }
        }

        bool setSamplerUnit(const std::string& sampler_name, uint32_t unit) {
            gosASSERT(!sampler_name.empty());
            // TODO: may also check that current program is equal to our program
            auto it = program_->samplers_.find(sampler_name);
            if(it != program_->samplers_.end()) {
                it->second->setUnit(unit);
                return true;
            }
            return false;
        }

        bool setUniformBlock(const std::string& uniform_block_name, uint32_t unit) {
            gosASSERT(!uniform_block_name.empty());
            auto it = program_->uniform_blocks_.find(uniform_block_name);
            if(it != program_->uniform_blocks_.end()) {
				//glBindBufferBase(GL_UNIFORM_BUFFER, , unit);
				// the program keeps it, so skip repeats (this runs per draw on the mesh path)
				if(it->second->binding_ != (GLint)unit) {
					glUniformBlockBinding(program_->shp_, it->second->index_, unit);
					it->second->binding_ = (GLint)unit;
				}
                return true;
            }
            return false;
        }

        bool setTransform(const mat4& m) {
            program_->setMat4(s_mvp, m);
            return true;
        }

		bool setFogColor(const vec4& fog_color) {
            program_->setFloat4(s_fog_color, fog_color);
            return true;
		}

        void apply() {
            gosASSERT(program_);
            program_->apply();
        }

        const char* getName() const { return name_; }

        // TODO: think how to not expose this
        glsl_program* getShader() { return program_; }

		void endVertexDeclaration() {

			glDisableVertexAttribArray(pos_loc);

			if (color_loc != -1) {
				glDisableVertexAttribArray(color_loc);
			}

			if (spec_color_and_fog_loc != -1) {
				glDisableVertexAttribArray(spec_color_and_fog_loc);
			}

			if (texcoord_loc != -1) {
				glDisableVertexAttribArray(texcoord_loc);
			}
		}

		void end() {
            glUseProgram(0);
        }

    private:
        gosRenderMaterial():
            program_(NULL)
            , name_(NULL)
            , pos_loc(-1)
            , color_loc(-1)
            , spec_color_and_fog_loc(-1)
            , texcoord_loc(-1)
        {
        }

        glsl_program* program_;
        char* name_;
        GLint pos_loc;
        GLint color_loc;
        GLint spec_color_and_fog_loc;
        GLint texcoord_loc;
};

const std::string gosRenderMaterial::s_mvp = std::string("mvp");
const std::string gosRenderMaterial::s_fog_color = std::string("fog_color");

class gosMesh {
    public:
        typedef WORD INDEX_TYPE;

        static gosMesh* makeMesh(gosPRIMITIVETYPE prim_type, int vertex_capacity, int index_capacity = 0) {
            // GPU buffers hold several draws' worth, see streamToBuffer()
            const size_t vb_size = STREAM_BUFFER_DRAWS * sizeof(gos_VERTEX) * vertex_capacity;
            GLuint vb = makeBuffer(GL_ARRAY_BUFFER, 0, vb_size, GL_DYNAMIC_DRAW);
            if(!vb)
                return NULL;

            GLuint ib = 0;
            const size_t ib_size = STREAM_BUFFER_DRAWS * sizeof(INDEX_TYPE) * index_capacity;
            if(index_capacity > 0) {
                ib = makeBuffer(GL_ELEMENT_ARRAY_BUFFER, 0, ib_size, GL_DYNAMIC_DRAW);
                if(!ib)
                    return NULL;
            }

            gosMesh* mesh = new gosMesh(prim_type, vertex_capacity, index_capacity);
            mesh->vb_ = vb;
            mesh->ib_ = ib;
            mesh->vb_size_ = vb_size;
            mesh->ib_size_ = ib_size;
            mesh->pvertex_data_ = new gos_VERTEX[vertex_capacity];
            mesh->pindex_data_ = new INDEX_TYPE[index_capacity];
            return mesh;
        }

        static void destroy(gosMesh* pmesh) {

            gosASSERT(pmesh);

            delete[] pmesh->pvertex_data_;
            delete[] pmesh->pindex_data_;

            GLuint b[] = {pmesh->vb_, pmesh->ib_};
            glDeleteBuffers(sizeof(b)/sizeof(b[0]), b);
        }

        bool addVertices(gos_VERTEX* vertices, int count) {
            if(num_vertices_ + count <= vertex_capacity_) {
                memcpy(pvertex_data_ + num_vertices_, vertices, sizeof(gos_VERTEX)*count);
                num_vertices_ += count;
                return true;
            }
            return false;
        }

        bool addIndices(INDEX_TYPE* indices, int count) {
            if(num_indices_ + count <= index_capacity_) {
                memcpy(pindex_data_ + num_indices_, indices, sizeof(INDEX_TYPE)*count);
                num_indices_ += count;
                return true;
            }
            return false;
        }

        int getVertexCapacity() const { return vertex_capacity_; }
        int getIndexCapacity() const { return index_capacity_; }
        int getNumVertices() const { return num_vertices_; }
        int getNumIndices() const { return num_indices_; }
        const gos_VERTEX* getVertices() const { return pvertex_data_; }
        const WORD* getIndices() const { return pindex_data_; }

        int getIndexSizeBytes() const { return sizeof(INDEX_TYPE); }

        void rewind() { num_vertices_ = 0; num_indices_ = 0; }

        void draw(gosRenderMaterial* material) const;
        void drawIndexed(gosRenderMaterial* material) const;

		static void drawIndexed(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl, gosRenderMaterial* material);
		static void drawIndexed(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl);
		static void drawBatched(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl);
		static void endBatch();

		static const std::string s_tex1;
		static const std::string s_tex2;
		static const std::string s_tex3;

    private:

        // what a batch of draws left bound
        static HGOSBUFFER s_batch_ib;
        static HGOSBUFFER s_batch_vb;
        static HGOSVERTEXDECLARATION s_batch_vdecl;

        // GPU buffer size, in full CPU-side meshes
        static const int STREAM_BUFFER_DRAWS = 4;

        // streamToBuffer() result when the buffer could not be written
        static const size_t STREAM_FAILED = (size_t)-1;

        static size_t streamToBuffer(GLuint buf, GLenum target, size_t buf_size,
                size_t* offset, const void* data, size_t bytes);

        gosMesh(gosPRIMITIVETYPE prim_type, int vertex_capacity, int index_capacity)
            : vertex_capacity_(vertex_capacity)
            , index_capacity_(index_capacity)
            , num_vertices_(0)
            , num_indices_(0)
            , pvertex_data_(NULL)    
            , pindex_data_(NULL)    
            , prim_type_(prim_type)
            , vb_(-1)  
            ,ib_(-1) 
         {
         }

        int vertex_capacity_;
        int index_capacity_;
        int num_vertices_;
        int num_indices_;
        gos_VERTEX* pvertex_data_;
        INDEX_TYPE* pindex_data_;
        gosPRIMITIVETYPE prim_type_;

        GLuint vb_;
        GLuint ib_;
        size_t vb_size_ = 0;
        size_t ib_size_ = 0;
        // next free byte in vb_ / ib_
        mutable size_t vb_offset_ = 0;
        mutable size_t ib_offset_ = 0;
};

// Copies data into the next unused part of buf and returns its byte offset.
// Parts are not reused: when the buffer is full it is orphaned (the driver
// gives it new storage while draws in flight keep the old one), so a write
// never waits for the GPU or forces it to finish the frame early. Replaces a
// glBufferData per draw, which made the driver allocate new storage for every
// draw call. Returns STREAM_FAILED if the map or unmap fails; the caller must
// skip the draw, since that part of the buffer holds stale data.
size_t gosMesh::streamToBuffer(GLuint buf, GLenum target, size_t buf_size,
        size_t* offset, const void* data, size_t bytes)
{
    gosASSERT(bytes <= buf_size);

    // No GL_MAP_INVALIDATE_RANGE_BIT: the range is unused already, and the
    // Adreno driver (Quest 2) answers it with a kernel allocation per map,
    // which made every draw cost about 0.4 ms (4 fps instead of 76)
    GLbitfield access = GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT;
    if(*offset + bytes > buf_size) {
        *offset = 0;
        access = GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT;
    }

    glBindBuffer(target, buf);
    void* p = glMapBufferRange(target, (GLintptr)*offset, (GLsizeiptr)bytes, access);
    gosASSERT(p);
    // GL_FALSE from glUnmapBuffer means the data store was lost (e.g. a mode
    // switch)
    bool ok = false;
    if(p) {
        memcpy(p, data, bytes);
        ok = glUnmapBuffer(target) == GL_TRUE;
    }
    CHECK_GL_ERROR;
    if(!ok) {
        // gosASSERT is compiled out in release builds: say it once
        static bool reported = false;
        if(!reported) {
            SPEWALWAYS(("GRAPHICS", "streaming a %s buffer failed, draws skipped\n",
                    target == GL_ARRAY_BUFFER ? "vertex" : "index"));
            reported = true;
        }
        glBindBuffer(target, 0);
        return STREAM_FAILED;
    }

    const size_t at = *offset;
    *offset += bytes;
    return at;
}

const std::string gosMesh::s_tex1 = std::string("tex1");
const std::string gosMesh::s_tex2 = std::string("tex2");
const std::string gosMesh::s_tex3 = std::string("tex3");

void gosMesh::draw(gosRenderMaterial* material) const
{
    gosASSERT(material);

    if(num_vertices_ == 0)
        return;

    const size_t vb_at = streamToBuffer(vb_, GL_ARRAY_BUFFER, vb_size_, &vb_offset_,
            pvertex_data_, num_vertices_*sizeof(gos_VERTEX));
    if(vb_at == STREAM_FAILED)
        return;

    material->apply();

    material->setSamplerUnit(s_tex1, 0);

	glBindBuffer(GL_ARRAY_BUFFER, vb_);
    CHECK_GL_ERROR;

    material->applyVertexDeclaration(vb_at);
    CHECK_GL_ERROR;

    GLenum pt = GL_TRIANGLES;
    switch(prim_type_) {
        case PRIMITIVE_POINTLIST:
            pt = GL_POINTS;
            break;
        case PRIMITIVE_LINELIST:
            pt = GL_LINES;
            break;
        case PRIMITIVE_TRIANGLELIST:
            pt = GL_TRIANGLES;
            break;
        default:
            gosASSERT(0 && "Wrong primitive type");
    }

    countDraw(pt, num_vertices_);
    glDrawArrays(pt, 0, num_vertices_);

    material->endVertexDeclaration();
    material->end();

	glBindBuffer(GL_ARRAY_BUFFER, 0);

}

void gosMesh::drawIndexed(gosRenderMaterial* material) const
{
    gosASSERT(material);

    if(num_vertices_ == 0)
        return;

    const size_t vb_at = streamToBuffer(vb_, GL_ARRAY_BUFFER, vb_size_, &vb_offset_,
            pvertex_data_, num_vertices_*sizeof(gos_VERTEX));
    const size_t ib_at = streamToBuffer(ib_, GL_ELEMENT_ARRAY_BUFFER, ib_size_, &ib_offset_,
            pindex_data_, num_indices_*sizeof(INDEX_TYPE));
    if(vb_at == STREAM_FAILED || ib_at == STREAM_FAILED)
        return;

    material->apply();

    material->setSamplerUnit(s_tex1, 0);

	glBindBuffer(GL_ARRAY_BUFFER, vb_);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib_);
    CHECK_GL_ERROR;

    // indices are relative to the first vertex, so offset the attributes
    material->applyVertexDeclaration(vb_at);
    CHECK_GL_ERROR;

    GLenum pt = GL_TRIANGLES;
    switch(prim_type_) {
        case PRIMITIVE_POINTLIST:
            pt = GL_POINTS;
            break;
        case PRIMITIVE_LINELIST:
            pt = GL_LINES;
            break;
        case PRIMITIVE_TRIANGLELIST:
            pt = GL_TRIANGLES;
            break;
        default:
            gosASSERT(0 && "Wrong primitive type");
    }

    countDraw(pt, num_indices_);
    glDrawElements(pt, num_indices_, getIndexSizeBytes()==2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT, BUFFER_OFFSET(ib_at));

    material->endVertexDeclaration();
    material->end();

	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

}

void gosMesh::drawIndexed(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl, gosRenderMaterial* material)
{
	gosASSERT(material);

	int index_size = ib->element_size_;
	gosASSERT(index_size == 2 || index_size == 4);

	if (ib->count_ == 0)
		return;

	material->apply();
	CHECK_GL_ERROR;

	material->setSamplerUnit(s_tex1, 0);
	CHECK_GL_ERROR;

	glBindBuffer(GL_ARRAY_BUFFER, vb->buffer_);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib->buffer_);
	CHECK_GL_ERROR;

	vdecl->apply();
	CHECK_GL_ERROR;

	GLenum pt = GL_TRIANGLES;
	countDraw(pt, ib->count_);
	glDrawElements(pt, ib->count_, index_size == 2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT, NULL);

	vdecl->end();
	material->end();

	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

}

void gosMesh::drawIndexed(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl)
{
	int index_size = ib->element_size_;
	gosASSERT(index_size == 2 || index_size == 4);

	if (ib->count_ == 0)
		return;

	CHECK_GL_ERROR;

	glBindBuffer(GL_ARRAY_BUFFER, vb->buffer_);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib->buffer_);
	CHECK_GL_ERROR;

	vdecl->apply();
	CHECK_GL_ERROR;

	GLenum pt = GL_TRIANGLES;
	countDraw(pt, ib->count_);
	glDrawElements(pt, ib->count_, index_size == 2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT, NULL);

	vdecl->end();

	//material->end();
	glUseProgram(0);

	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

}

HGOSBUFFER gosMesh::s_batch_ib = nullptr;
HGOSBUFFER gosMesh::s_batch_vb = nullptr;
HGOSVERTEXDECLARATION gosMesh::s_batch_vdecl = nullptr;

// drawIndexed() leaving everything bound for the next draw, which sets only
// what differs. Instances of a shape share their buffers.
void gosMesh::drawBatched(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl)
{
	int index_size = ib->element_size_;
	gosASSERT(index_size == 2 || index_size == 4);

	if (ib->count_ == 0)
		return;

	if (ib != s_batch_ib) {
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib->buffer_);
		s_batch_ib = ib;
	}
	if (vb != s_batch_vb || vdecl != s_batch_vdecl) {
		if (vdecl != s_batch_vdecl) {
			if (s_batch_vdecl)
				s_batch_vdecl->end();
			s_batch_vdecl = vdecl;
		}
		glBindBuffer(GL_ARRAY_BUFFER, vb->buffer_);
		s_batch_vb = vb;
		vdecl->apply();
	}

	GLenum pt = GL_TRIANGLES;
	countDraw(pt, ib->count_);
	glDrawElements(pt, ib->count_, index_size == 2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT, NULL);
}

void gosMesh::endBatch()
{
	if (s_batch_vdecl)
		s_batch_vdecl->end();
	s_batch_vdecl = nullptr;
	s_batch_vb = nullptr;
	s_batch_ib = nullptr;

	glUseProgram(0);

	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
	CHECK_GL_ERROR;
}



class gosTexture {
    public:
        gosTexture(gos_TextureFormat fmt, const char* fname, DWORD hints, BYTE* pdata, DWORD size, bool from_memory)
        {

	        //if(fmt == gos_Texture_Detect || /*fmt == gos_Texture_Keyed ||*/ fmt == gos_Texture_Bump || fmt == gos_Texture_Normal)
            //     PAUSE((""));

            format_ = fmt;
            if(fname) {
                filename_ = new char[strlen(fname)+1];
                strcpy(filename_, fname);
            } else {
                filename_ = 0;
            }
            texname_ = NULL;

            hints_ = hints;

            plocked_area_ = NULL;

            size_ = 0;
            pcompdata_ = NULL;
            if(size) {
                size_ = size;
                pcompdata_ = new BYTE[size];
                memcpy(pcompdata_, pdata, size);
            }

            is_locked_ = false;
            lock_type_read_only_ = false;
            is_from_memory_ = from_memory;
        }

        gosTexture(gos_TextureFormat fmt, DWORD hints, DWORD w, DWORD h, const char* texname)
        {
	        //if(fmt == gos_Texture_Detect /*|| fmt == gos_Texture_Keyed*/ || fmt == gos_Texture_Bump || fmt == gos_Texture_Normal)
            //     PAUSE((""));

            format_ = fmt;
            if(texname) {
                texname_ = new char[strlen(texname)+1];
                strcpy(texname_, texname);
            } else {
                texname_ = 0;
            }
            filename_ = NULL;
            hints_ = hints;

            plocked_area_ = NULL;

            size_ = 0;
            pcompdata_ = NULL;
            tex_.w = w;
            tex_.h = h;

            is_locked_ = false;
            lock_type_read_only_ = false;
            is_from_memory_ = true;
        }

        bool createHardwareTexture();

        ~gosTexture() {

            //SPEW(("Destroying texture: %s\n", filename_));

            gosASSERT(is_locked_ == false);

            if(pcompdata_)
                delete[] pcompdata_;
            if(filename_)
                delete[] filename_;
            if(texname_)
                delete[] texname_;

            destroyTexture(&tex_);
        }

        // owns its buffers and the GL texture, freed by the destructor: not copyable
        gosTexture(const gosTexture&) = delete;
        gosTexture& operator=(const gosTexture&) = delete;

        uint32_t getTextureId() const { return tex_.id; }
        TexType getTextureType() const { return tex_.type_; }

        BYTE* Lock(int mipl_level, bool is_read_only, int* pitch) {
            gosASSERT(is_locked_ == false);
            is_locked_ = true;
            // TODO:
            gosASSERT(pitch);
            *pitch = tex_.w;

            gosASSERT(!plocked_area_);
#if 0 
            glBindTexture(GL_TEXTURE_2D, tex_.id);
            GLint pack_row_length;
            GLint pack_alignment;
            glGetIntegerv(GL_PACK_ROW_LENGTH, &pack_row_length);
            glGetIntegerv(GL_PACK_ALIGNMENT, &pack_alignment);
            glBindTexture(GL_TEXTURE_2D, 0);
#endif
            // always return rgba8 formatted data
            lock_type_read_only_ = is_read_only;
            const uint32_t ts = tex_.w*tex_.h * getTexFormatPixelSize(TF_RGBA8);
            plocked_area_ = new BYTE[ts];
            getTextureData(tex_, 0, plocked_area_, TF_RGBA8);
            for(int y=0;y<tex_.h;++y) {
                for(int x=0;x<tex_.w;++x) {
                    DWORD rgba = ((DWORD*)plocked_area_)[tex_.w*y + x];
                    DWORD r = rgba&0xff;
                    DWORD g = (rgba&0xff00)>>8;
                    DWORD b = (rgba&0xff0000)>>16;
                    DWORD a = (rgba&0xff000000)>>24;
                    DWORD bgra = (a<<24) | (r<<16) | (g<<8) | b;
                    ((DWORD*)plocked_area_)[tex_.w*y + x] = bgra;
                }
            }
            return plocked_area_;
        }

        void Unlock() {
            gosASSERT(is_locked_ == true);
        
            if(!lock_type_read_only_) {
                for(int y=0;y<tex_.h;++y) {
                    for(int x=0;x<tex_.w;++x) {
                        DWORD bgra = ((DWORD*)plocked_area_)[tex_.w*y + x];
                        DWORD b = bgra&0xff;
                        DWORD g = (bgra&0xff00)>>8;
                        DWORD r = (bgra&0xff0000)>>16;
                        DWORD a = (bgra&0xff000000)>>24;
                        DWORD argb = (a<<24) | (b<<16) | (g<<8) | r;
                        ((DWORD*)plocked_area_)[tex_.w*y + x] = argb;
                    }
                }
                updateTexture(tex_, plocked_area_, TF_RGBA8);
            }

            delete[] plocked_area_;
            plocked_area_ = NULL;

            is_locked_ = false;
        }

        void getTextureInfo(gosTextureInfo* texinfo) const {
            gosASSERT(texinfo);
            texinfo->width_ = tex_.w;
            texinfo->height_ = tex_.h;
            texinfo->format_ = format_;
        }

        void Update(unsigned char* data, DWORD size) {
            gosASSERT(tex_.w*tex_.h * getTexFormatPixelSize(tex_.fmt_) >= size);
            updateTexture(tex_, data, TF_COUNT/*tex_.fmt_*/);
        }

        // Sampler state belongs to the texture object, so only set it when it
        // changes. The texture must be bound.
        void applySamplerParams(TexAddressMode address_mode, TexFilterMode filter) {
            if(sampler_address_ != address_mode || sampler_filter_ != filter) {
                setSamplerParams(tex_, address_mode, filter);
                sampler_address_ = address_mode;
                sampler_filter_ = filter;
            }
        }

    private:
        void setTexture(const Texture& t) {
            tex_ = t;
            // a new GL texture object starts with its own sampler state
            sampler_address_ = -1;
            sampler_filter_ = -1;
        }

        BYTE* pcompdata_;
        BYTE* plocked_area_;
        DWORD size_;
        Texture tex_;
        int sampler_address_ = -1;
        int sampler_filter_ = -1;

        gos_TextureFormat format_;
        char* filename_;
        char* texname_;
        DWORD hints_;

        bool is_locked_;
        bool lock_type_read_only_;
        bool is_from_memory_; // not loaded from file
};

struct gosTextAttribs {
    HGOSFONT3D FontHandle;
    DWORD Foreground;
    float Size;
    bool WordWrap;
    bool Proportional;
    bool Bold;
    bool Italic;
    DWORD WrapType;
    bool DisableEmbeddedCodes;
};

static void makeKindaSolid(Image& img) {
    // have to do this, otherwise texutre with zero alpha could be drawn with alpha blend enabled, evel though logically aplha blend should not be enabled!
    // (happens when drawing terrain, see TerrainQuad::draw() case when no detail and no owerlay bu t isCement is true)
    DWORD* pixels = (DWORD*)img.getPixels();
    for(int y=0;y<img.getHeight(); ++y) {
        for(int x=0;x<img.getWidth(); ++x) {
            DWORD pix = pixels[y*img.getWidth() + x];
            pixels[y*img.getWidth() + x] = pix | 0xff000000;
        }
    }
}

static bool doesLookLikeAlpha(const Image& img) {
    gosASSERT(img.getFormat() == FORMAT_RGBA8);

    DWORD* pixels = (DWORD*)img.getPixels();
    for(int y=0;y<img.getHeight(); ++y) {
        for(int x=0;x<img.getWidth(); ++x) {
            DWORD pix = pixels[y*img.getWidth() + x];
            if((0xFF000000 & pix) != 0xFF000000)
                return true;
        }
    }
    return false;
}

static gos_TextureFormat convertIfNecessary(Image& img, gos_TextureFormat gos_format) {

    const bool has_alpha_channel = FORMAT_RGBA8 == img.getFormat();

    if(gos_format == gos_Texture_Detect) {
        bool has_alpha = has_alpha_channel ? doesLookLikeAlpha(img) : false;
        gos_format = has_alpha ? gos_Texture_Alpha : gos_Texture_Solid;
    }

    if(gos_format == gos_Texture_Solid && has_alpha_channel)
        makeKindaSolid(img);

    return gos_format;
}

bool gosTexture::createHardwareTexture() {

    if(!is_from_memory_) {

        gosASSERT(filename_);

        Image img;
        if(!img.loadFromFile(filename_)) {
            SPEW(("DBG", "failed to load texture from file: %s\n", filename_));
            return false;
        }

        // check for only those formats, because lock.unlock may incorrectly work with different channes size (e.g. 16 or 32bit or floats)
        FORMAT img_fmt = img.getFormat();
        if(img_fmt != FORMAT_RGB8 && img_fmt != FORMAT_RGBA8) {
            STOP(("Unsupported texture format when loading %s\n", filename_));
        }

        TexFormat tf = img_fmt == FORMAT_RGB8 ? TF_RGB8 : TF_RGBA8;

        format_ = convertIfNecessary(img, format_);

        setTexture(create2DTexture(img.getWidth(), img.getHeight(), tf, img.getPixels()));
        return tex_.isValid();

    } else if(pcompdata_ && size_ > 0) {

        // TODO: this is texture from memory, so maybe do not load it from file eh?

        Image img;
        if(!img.loadTGA(pcompdata_, size_)) {
            SPEW(("DBG", "failed to load texture from data, filename: %s, texname: %s\n", filename_? filename_ : "NO FILENAME", texname_?texname_:"NO TEXNAME"));
            return false;
        }

        FORMAT img_fmt = img.getFormat();

        if(img_fmt != FORMAT_RGB8 && img_fmt != FORMAT_RGBA8) {
            STOP(("Unsupported texture format when loading %s\n", filename_));
        }

        TexFormat tf = img_fmt == FORMAT_RGB8 ? TF_RGB8 : TF_RGBA8;

        format_ = convertIfNecessary(img, format_);

        setTexture(create2DTexture(img.getWidth(), img.getHeight(), tf, img.getPixels()));
        return tex_.isValid();
    } else {
        gosASSERT(tex_.w >0 && tex_.h > 0);

        // TODO: check format_ and do appropriate stuff
        TexFormat tf = format_ == gos_Texture_Luminance ? TF_R8 : TF_RGBA8; 
        DWORD* pdata = new DWORD[tex_.w*tex_.h];
        if(format_ == gos_Texture_Luminance) {
            memset(pdata, 0, tex_.w*tex_.h);
        } else {
            for(int i=0;i<tex_.w*tex_.h;++i)
                pdata[i] = 0xFF00FFFF;
        }
        setTexture(create2DTexture(tex_.w, tex_.h, tf, (const uint8_t*)pdata));
        delete[] pdata;
        return tex_.isValid();
    }

}

////////////////////////////////////////////////////////////////////////////////
// UTF-8 decoding helpers.  The stock game treats every byte of a string as one
// glyph; Chinese text comes back from the runtime override as UTF-8, so all
// text measuring/drawing paths must walk codepoints instead of bytes.
// Invalid/truncated sequences are consumed one byte at a time (old behaviour).
static uint32_t zhUtf8Next(const char* text, int count, int& pos)
{
    unsigned char c = (unsigned char)text[pos];
    if(c < 0x80) {
        pos += 1;
        return c;
    }
    // ZH_PATCH: every continuation byte must really be 0x80..0xBF.  The old
    // code masked with &0x3F without checking, so a damaged byte such as '?'
    // (0x3F) as the tail of "砲" (E7 A0 B2 -> E7 A0 3F) decoded to a bogus
    // codepoint (U+783F 砿) that is absent from the atlas -> blank glyph.
    // Validate the full sequence; on any malformed input consume ONE byte and
    // return U+FFFD so a bad tail can never poison the following characters.
    if(c >= 0xC2 && c <= 0xDF) {
        if(pos + 1 < count) {
            unsigned char c1 = (unsigned char)text[pos + 1];
            if(c1 >= 0x80 && c1 <= 0xBF) {
                uint32_t cp = ((uint32_t)(c & 0x1F) << 6) | ((uint32_t)(c1 & 0x3F));
                pos += 2;
                return cp;
            }
        }
        pos += 1;
        return 0xFFFD;
    }
    if(c >= 0xE0 && c <= 0xEF) {
        if(pos + 2 < count) {
            unsigned char c1 = (unsigned char)text[pos + 1];
            unsigned char c2 = (unsigned char)text[pos + 2];
            // reject overlong encodings and surrogates
            bool valid = (c1 >= 0x80 && c1 <= 0xBF) && (c2 >= 0x80 && c2 <= 0xBF);
            if(c == 0xE0) valid = valid && (c1 >= 0xA0);
            if(c == 0xED) valid = valid && (c1 <= 0x9F);
            if(valid) {
                uint32_t cp = ((uint32_t)(c & 0x0F) << 12) |
                              ((uint32_t)(c1 & 0x3F) << 6) |
                              ((uint32_t)(c2 & 0x3F));
                pos += 3;
                return cp;
            }
        }
        pos += 1;
        return 0xFFFD;
    }
    if(c >= 0xF0 && c <= 0xF4) {
        if(pos + 3 < count) {
            unsigned char c1 = (unsigned char)text[pos + 1];
            unsigned char c2 = (unsigned char)text[pos + 2];
            unsigned char c3 = (unsigned char)text[pos + 3];
            bool valid = (c1 >= 0x80 && c1 <= 0xBF) && (c2 >= 0x80 && c2 <= 0xBF) &&
                         (c3 >= 0x80 && c3 <= 0xBF);
            if(c == 0xF0) valid = valid && (c1 >= 0x90);
            if(c == 0xF4) valid = valid && (c1 <= 0x8F);
            if(valid) {
                uint32_t cp = ((uint32_t)(c & 0x07) << 18) |
                              ((uint32_t)(c1 & 0x3F) << 12) |
                              ((uint32_t)(c2 & 0x3F) << 6) |
                              ((uint32_t)(c3 & 0x3F));
                pos += 4;
                return cp;
            }
        }
        pos += 1;
        return 0xFFFD;
    }
    pos += 1;
    return 0xFFFD;
}

static int zhUtf8Count(const char* text, int count)
{
    int n = 0;
    for(int i = 0; i < count; ++n)
        zhUtf8Next(text, count, i);
    return n;
}

////////////////////////////////////////////////////////////////////////////////
class gosFont {
        friend class gosRenderer;
    public:
        static gosFont* load(const char* fontFile);

        int getMaxCharWidth() const { return gi_.max_advance_; }
        int getMaxCharHeight() const { return gi_.font_line_skip_; }
        int getFontAscent() const { return gi_.font_ascent_; }

        int getCharWidth(int c) const;
        void getCharUV(int c, uint32_t* u, uint32_t* v) const;
        int getCharAdvance(int c) const;
        const gosGlyphMetrics& getGlyphMetrics(int c) const;
        // ZH_PATCH: atlas texels per logical pixel (1 for stock fonts).
        int getSuperSample() const { return (int)(gi_.super_sample_ ? gi_.super_sample_ : 1u); }

    private:
        int glyphIndex(int c) const;
    public:

        DWORD getTextureId() const { return tex_id_; }
        const char* getName() const { return font_name_; }
        const char* getId() const { return font_id_; }

        uint32_t getRefCount() { return ref_count_; }
        uint32_t addRef() { return ++ref_count_; }
        uint32_t decRef() { gosASSERT(ref_count_>0); return --ref_count_; }

    private:
        static uint32_t destroy(gosFont* font);
        gosFont():font_name_(0), font_id_(0), tex_id_(0), ref_count_(1) {};
        ~gosFont();

        char* font_name_;
        char* font_id_;
        gosGlyphInfo gi_;
        DWORD tex_id_;
        uint32_t ref_count_;
};


////////////////////////////////////////////////////////////////////////////////
class gosRenderer {

    friend class gosShapeRenderer;

    typedef uint32_t RenderState[gos_MaxState];
	static const std::string s_Foreground;

    public:
        gosRenderer(graphics::RenderContextHandle ctx_h, graphics::RenderWindowHandle win_h, int w, int h) {
            width_ = w;
            height_ = h;
            ctx_h_ = ctx_h;
            win_h_ = win_h;

            // init() creates the meshes and materials and sets the rest;
            // until then everything reads as empty
            reqWidth = reqHeight = reqBitDepth = reqAntiAlias = 0;
            reqGotoFullscreen = false;
            pendingRequest = false;
            renderStatesStackPointer = -1;
            curTextAttribs_ = gosTextAttribs();
            curTextPosX_ = curTextPosY_ = 0;
            curTextFracX_ = curTextFracY_ = 0.0f;
            eyeTextScaleX_ = eyeTextScaleY_ = 0.0f;
            curTextLeft_ = curTextTop_ = curTextRight_ = curTextBottom_ = 0;
            clearDepth_ = clearColor_ = clearStencil_ = false;
            clearDepthValue_ = 0.0f;
            clearColorValue_ = clearStencilValue_ = 0;
            viewportTop_ = viewportLeft_ = viewportBottom_ = viewportRight_ = 0.0f;
            quads_ = tris_ = indexed_tris_ = lines_ = points_ = text_ = NULL;
            basic_material_ = basic_tex_material_ = text_material_ = NULL;
            basic_lighted_material_ = basic_tex_lighted_material_ = NULL;
            YCbCr_material_ = NULL;
            num_draw_calls_ = num_draw_calls_to_draw_ = 0;
            break_on_draw_call_ = false;
            break_draw_call_num_ = 0;
        }

        uint32_t addTexture(gosTexture* texture) {
            gosASSERT(texture);
            textureList_.push_back(texture);
            return (uint32_t)(textureList_.size()-1);
        }

        uint32_t addFont(gosFont* font) {
            gosASSERT(font);
            fontList_.push_back(font);
            return (uint32_t)(fontList_.size()-1);
        }

		uint32_t addBuffer(gosBuffer* buffer) {
			gosASSERT(buffer);
			bufferList_.push_back(buffer);
			return (uint32_t)(bufferList_.size() - 1);
		}

		uint32_t addVertexDeclaration(gosVertexDeclaration* vdecl) {
			gosASSERT(vdecl);
			vertexDeclarationList_.push_back(vdecl);
			return (uint32_t)(vertexDeclarationList_.size() - 1);
		}

        // TODO: do same as with texture?
        void deleteFont(gosFont* font) {
            // FIXME: bad use object list, with stable ids
            // to not waste space
            
            struct equals_to {
                gosFont* fnt_;
                bool operator()(gosFont* fnt) {
                    return fnt == fnt_;
                }
            };

            equals_to eq = equals_to();
            eq.fnt_ = font;

            std::vector<gosFont*>::iterator it = 
                std::find_if(fontList_.begin(), fontList_.end(), eq);
            if(it != fontList_.end())
            {
                gosFont* font = *it;
                if(0 == gosFont::destroy(font))
                    fontList_.erase(it);
            }
        }

		bool deleteBuffer(gosBuffer* buffer) {
			std::vector<gosBuffer*>::iterator it = std::find(bufferList_.begin(), bufferList_.end(), buffer);
			if (it != bufferList_.end())
			{
				bufferList_.erase(it);
				return true;
			}
			return false;
		}

		bool deleteVertexDeclaration(gosVertexDeclaration* vdecl) {
			std::vector<gosVertexDeclaration*>::iterator it = std::find(vertexDeclarationList_.begin(), vertexDeclarationList_.end(), vdecl);
			if (it != vertexDeclarationList_.end())
			{
				vertexDeclarationList_.erase(it);
				return true;
			}
			return false;
		}

        gosFont* findFont(const char* font_id) {
            
            struct equals_to {
                const char* font_id_;
                bool operator()(const gosFont* fnt) {
                    return strcmp(fnt->getId(), font_id_)==0;
                }
            };

            equals_to eq = equals_to();
            eq.font_id_ = font_id;

            std::vector<gosFont*>::iterator it = 
                std::find_if(fontList_.begin(), fontList_.end(), eq);
            if(it != fontList_.end())
                return *it;
            return NULL;
        }

        gosTexture* getTexture(DWORD texture_id) {
            // TODO: return default texture
            if(texture_id == INVALID_TEXTURE_ID) {
                gosASSERT(0 && "Should not be requested");
                return NULL;
            }
            gosASSERT(textureList_.size() > texture_id);
            gosASSERT(textureList_[texture_id] != 0);
            return textureList_[texture_id];
        }

        void deleteTexture(DWORD texture_id) {
            // FIXME: bad use object list, with stable ids
            // to not waste space
            gosASSERT(textureList_.size() > texture_id);
            delete textureList_[texture_id];
            textureList_[texture_id] = 0;
        }

        uint32_t getFlagsFromStates()
        {
            // renderStates_, what the next draw will use: curStates_ is the last
            // draw's, so a mesh node's first draw picked the other node's variant
            return renderStates_[gos_State_AlphaTest] ? SHADER_FLAG_INDEX_TO_MASK(gosGLOBAL_SHADER_FLAGS::ALPHA_TEST) : 0;
        }

        gosRenderMaterial* getRenderMaterial(const char* name) {

            uint32_t flags = getFlagsFromStates();
            return materialDB_[name][flags];
        }

        gosTextAttribs& getTextAttributes() { return curTextAttribs_; }
        void setTextPos(int x, int y) { curTextPosX_ = x; curTextPosY_ = y; curTextFracX_ = curTextFracY_ = 0.0f; }
        void getTextPos(int& x, int& y) { x = curTextPosX_; y = curTextPosY_; }
        // Text drawn in a head-tracked eye (gos_SetStereoEye; 0 otherwise),
        // scaled by these. A position then keeps its fraction: the eye moves
        // smoothly under text that is world-anchored, and whole window pixels
        // would make it step, differently in each eye.
        void setEyeTextScale(float scale_x, float scale_y) { eyeTextScaleX_ = scale_x; eyeTextScaleY_ = scale_y; }
        float getEyeTextScaleX() const { return eyeTextScaleX_; }
        float getEyeTextScaleY() const { return eyeTextScaleY_; }
        void setTextPosFloat(float x, float y) {
            curTextPosX_ = (int)x;
            curTextPosY_ = (int)y;
            curTextFracX_ = eyeTextScaleX_ > 0.0f ? x - (float)curTextPosX_ : 0.0f;
            curTextFracY_ = eyeTextScaleX_ > 0.0f ? y - (float)curTextPosY_ : 0.0f;
        }
        void setTextRegion(int Left, int Top, int Right, int Bottom) {
            curTextLeft_ = Left;
            curTextTop_ = Top;
            curTextRight_ = Right;
            curTextBottom_ = Bottom;
        }

        DWORD getClearColorValue() const { return clearColorValue_; }
        int getTextRegionWidth() { return curTextRight_ - curTextLeft_; }
        int getTextRegionHeight() { return curTextBottom_ - curTextTop_; }

        void setupViewport(bool FillZ, float ZBuffer, bool FillBG, DWORD BGColor, float top, float left, float bottom, float right, bool ClearStencil = 0, DWORD StencilValue = 0) {

            clearDepth_ = FillZ;
            clearDepthValue_ = ZBuffer;
            clearColor_ = FillBG;
            clearColorValue_ = BGColor;
            clearStencil_ = ClearStencil;
            clearStencilValue_ = StencilValue;
            viewportTop_ = top;
            viewportLeft_ = left;
            viewportBottom_ = bottom;
            viewportRight_ = right;
        }

        void getViewportTransform(float* viewMulX, float* viewMulY, float* viewAddX, float* viewAddY) {
            gosASSERT(viewMulX && viewMulY && viewAddX && viewAddY);
            *viewMulX = (viewportRight_ - viewportLeft_)*width_;
            *viewMulY = (viewportBottom_ - viewportTop_)*height_;
            *viewAddX = viewportLeft_ * width_;
            *viewAddY = viewportTop_ * height_;
        }

		void setRenderViewport(const vec4& vp) { render_viewport_ = vp; }
		vec4 getRenderViewport() { return render_viewport_; }

		const mat4& getProj2Screen() { return projection_; }

        void setRenderState(gos_RenderState RenderState, int Value) {
            renderStates_[RenderState] = Value;
        }

        int getRenderState(gos_RenderState RenderState) const {
            return renderStates_[RenderState];
        }

        void setScreenMode(DWORD width, DWORD height, DWORD bit_depth, bool GotoFullScreen, bool anti_alias) {
            reqWidth = width;
            reqHeight = height;
            reqBitDepth = bit_depth;
            reqAntiAlias = anti_alias;
            reqGotoFullscreen = GotoFullScreen;
            pendingRequest = true;
        }

        void pushRenderStates();
        void popRenderStates();

        void applyRenderStates();

        void startMergedDraw(gosMesh* mesh, int num_vertices);
        void drawMerged();  // before anything else that needs GL

        void drawQuads(gos_VERTEX* vertices, int count);
        void drawLines(gos_VERTEX* vertices, int count);
        void drawPoints(gos_VERTEX* vertices, int count);
        void drawTris(gos_VERTEX* vertices, int count);
        void drawIndexedTris(gos_VERTEX* vertices, int num_vertices, WORD* indices, int num_indices);
		void drawIndexedTris(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl, const float* mvp);
		void drawIndexedTris(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl);
		void drawBatched(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl);
        void drawText(const char* text);

        void beginFrame();
        void endFrame();

        void init();
        void destroy();
        void flush();

        // debug interface
        void setNumDrawCallsToDraw(uint32_t num) { num_draw_calls_to_draw_ = num; }
        uint32_t getNumDrawCallsToDraw() { return num_draw_calls_to_draw_; }
        void setBreakOnDrawCall(bool b_break) { break_on_draw_call_ = b_break; }
        bool getBreakOnDrawCall() { return break_on_draw_call_; }
        void setBreakDrawCall(uint32_t num) { break_draw_call_num_ = num; }

        graphics::RenderContextHandle getRenderContextHandle() { return ctx_h_; }

        uint32_t getRenderState(gos_RenderState render_state) { return curStates_[render_state]; }

        gosRenderMaterial* selectBasicRenderMaterial(const RenderState& rs) const ;
        gosRenderMaterial* selectLightedRenderMaterial(const RenderState& rs) const ;

		void handleEvents();

    private:

        gosMesh* merging_ = nullptr;                // with vertices waiting to draw
        uint32_t mergedStates_[gos_MaxState] = {};
        bool beforeDrawCall();
        void afterDrawCall();

        // render target size
        int width_;
        int height_;
        graphics::RenderContextHandle ctx_h_;
        graphics::RenderWindowHandle win_h_;

        // fits vertices into viewport
        mat4 projection_;

		vec4 fog_color_;

        void initRenderStates();

        std::vector<gosTexture*> textureList_;
        std::vector<gosFont*> fontList_;
        std::vector<gosBuffer*> bufferList_;
        std::vector<gosVertexDeclaration*> vertexDeclarationList_;
        std::vector<gosRenderMaterial*> materialList_;
		typedef std::map<uint32_t, gosRenderMaterial*> MaterialDBValue_t;
		typedef std::map<std::string, MaterialDBValue_t> MaterialDB_t;
        MaterialDB_t materialDB_;

        DWORD reqWidth;
        DWORD reqHeight;
        DWORD reqBitDepth;
        DWORD reqAntiAlias;
        bool reqGotoFullscreen;
        bool pendingRequest;

        // states data
        RenderState curStates_;
        RenderState renderStates_;

        // Values last sent to GL for the fixed-function states, so
        // applyRenderStates() skips calls that would change nothing. -1 means
        // unknown; reset every frame because draw_screen() sets cull face and
        // depth mask directly.
        int glCulling_ = -1;
        int glZWrite_ = -1;
        int glZCompare_ = -1;
        int glAlphaMode_ = -1;
        int glAlphaToCoverage_ = -1;

        static const int RENDER_STATES_STACK_SIZE = 16;
        int renderStatesStackPointer;
        RenderState statesStack_[RENDER_STATES_STACK_SIZE];
        //

        // text data
        gosTextAttribs curTextAttribs_;

        int curTextPosX_;
        int curTextPosY_;
        float curTextFracX_;
        float curTextFracY_;
        float eyeTextScaleX_;
        float eyeTextScaleY_;

        int curTextLeft_;
        int curTextTop_;
        int curTextRight_;
        int curTextBottom_;
        //
        
        // viewport config
        bool clearDepth_;
        float clearDepthValue_;
        bool clearColor_;
        DWORD clearColorValue_;
        bool clearStencil_;
        DWORD clearStencilValue_;
        float viewportTop_;
        float viewportLeft_;
        float viewportBottom_;
        float viewportRight_;
        //

		vec4 render_viewport_;
        
        gosMesh* quads_;
        gosMesh* tris_;
        gosMesh* indexed_tris_;
        gosMesh* lines_;
        gosMesh* points_;
        gosMesh* text_;
        gosRenderMaterial* basic_material_;
        gosRenderMaterial* basic_tex_material_;
        gosRenderMaterial* text_material_;

        gosRenderMaterial* basic_lighted_material_;
        gosRenderMaterial* basic_tex_lighted_material_;
        gosRenderMaterial* YCbCr_material_;
        //
        uint32_t num_draw_calls_;
        uint32_t num_draw_calls_to_draw_;
        bool break_on_draw_call_;
        uint32_t break_draw_call_num_;

};

const std::string gosRenderer::s_Foreground = std::string("Foreground");

static GLuint gVAO = 0;

void gosRenderer::init() {
    initRenderStates();

    // x = 1/w; x =2*x - 1;
    // y = 1/h; y= 1- y; y =2*y - 1;
    // z = z;
    projection_ = mat4(
            2.0f / (float)width_, 0, 0.0f, -1.0f,
            0, -2.0f / (float)height_, 0.0f, 1.0f,
            0, 0, 1.0f, 0.0f,
            0, 0, 0.0f, 1.0f);

	graphics::get_drawable_size(win_h_, &Environment.drawableWidth, &Environment.drawableHeight);

    // setup viewport
    setupViewport(true, 1.0f, true, 0, 0.0f, 0.0f, 1.0f, 1.0f);

    quads_ = gosMesh::makeMesh(PRIMITIVE_TRIANGLELIST, 1024*10);
    gosASSERT(quads_);
    tris_ = gosMesh::makeMesh(PRIMITIVE_TRIANGLELIST, 1024*10);
    gosASSERT(tris_);
    indexed_tris_ = gosMesh::makeMesh(PRIMITIVE_TRIANGLELIST, 1024*10, 1024*10);
    gosASSERT(indexed_tris_);
    lines_ = gosMesh::makeMesh(PRIMITIVE_LINELIST, 1024*10);
    gosASSERT(lines_);
    points_= gosMesh::makeMesh(PRIMITIVE_POINTLIST, 1024*10);
    gosASSERT(points_);
    text_ = gosMesh::makeMesh(PRIMITIVE_TRIANGLELIST, 4024 * 6);
    gosASSERT(text_);


    const char* shader_list[] = {"gos_vertex", "gos_tex_vertex", "gos_text", "gos_vertex_lighted", "gos_tex_vertex_lighted", "gos_YCbCr"};
    gosRenderMaterial** shader_ptr_list[] = { &basic_material_, &basic_tex_material_, &text_material_, &basic_lighted_material_, &basic_tex_lighted_material_, &YCbCr_material_};

    static_assert(COUNTOF(shader_list) == COUNTOF(shader_ptr_list), "Arrays myst have same size");
    uint32_t combinations[] = {0, SHADER_FLAG_INDEX_TO_MASK(gosGLOBAL_SHADER_FLAGS::ALPHA_TEST)};

    for(size_t i=0; i<COUNTOF(combinations); ++i)
    {
        std::vector<std::string> defines;
        for(size_t bit = 0; bit < 32; ++bit)
        {
            uint32_t bit_mask = 1u<<bit;
            if(bit_mask & combinations[i])
            {
                std::string s = g_shader_flags[bit];
                defines.push_back(s);
            }
        }

        gosMaterialVariationHelper helper;
        helper.addDefines(defines);
        gosMaterialVariation mvar;
        helper.getMaterialVariation(mvar);

        //TODO: remove texture / no texture variants and move it to flags
        
        for(uint32_t sh_idx = 0; sh_idx < COUNTOF(shader_list); ++sh_idx)
        {
            gosRenderMaterial* pmat = gosRenderMaterial::load(shader_list[sh_idx], mvar);
            gosASSERT(pmat);
            // gosASSERT and SPEW are compiled out of release builds: say it
            if(!pmat)
                log_error("material %s (variant %u) failed to load\n", shader_list[sh_idx], combinations[i]);
            materialList_.push_back(pmat);
            materialDB_[ shader_list[sh_idx] ].insert(std::make_pair(combinations[i], pmat));

            if(i == 0) { // only assign materials once, using versions without any extra defines
                *shader_ptr_list[sh_idx] = pmat;
            }
        }
    }


    glGenVertexArrays(1, &gVAO);


    pendingRequest = false;

    num_draw_calls_ = 0;
    num_draw_calls_to_draw_ = 0;
    break_on_draw_call_ = false;
    break_draw_call_num_ = 0;

    // add fake texture so that no one will get 0 index, as it is invalid in this game
    DWORD tex_id = gos_NewEmptyTexture( gos_Texture_Solid, "DEBUG_this_is_not_a_real_texture_debug_it!", 1);
    (void)tex_id;
    gosASSERT(tex_id == INVALID_TEXTURE_ID);

	fog_color_ = vec4(1.0f, 1.0f, 1.0f, 1.0f);
}

void gosRenderer::destroy() {

    gosMesh::destroy(quads_);
    gosMesh::destroy(tris_);
    gosMesh::destroy(indexed_tris_);
    gosMesh::destroy(lines_);
    gosMesh::destroy(points_);
    gosMesh::destroy(text_);

    for(size_t i=0; i<fontList_.size(); i++) {
        gosRenderMaterial::destroy(materialList_[i]);
    }
    materialList_.clear();

    // delete fonts before textures, because they refer them
    for(size_t i=0; i<fontList_.size(); i++) {
        while(gosFont::destroy(fontList_[i])) {};
    }
    fontList_.clear();

    for(size_t i=0; i<textureList_.size(); i++) {
        delete textureList_[i];
    }
    textureList_.clear();

    glDeleteVertexArrays(1, &gVAO);

}

void gosRenderer::initRenderStates() {

	renderStates_[gos_State_Texture] = INVALID_TEXTURE_ID;
	renderStates_[gos_State_Texture2] = INVALID_TEXTURE_ID;
    renderStates_[gos_State_Texture3] = INVALID_TEXTURE_ID;
	renderStates_[gos_State_Filter] = gos_FilterNone;
	renderStates_[gos_State_ZCompare] = 1; 
    renderStates_[gos_State_ZWrite] = 1;
	renderStates_[gos_State_AlphaTest] = 0;
	renderStates_[gos_State_Perspective] = 1;
	renderStates_[gos_State_Specular] = 0;
	renderStates_[gos_State_Dither] = 0;
	renderStates_[gos_State_Clipping] = 0;	
	renderStates_[gos_State_WireframeMode] = 0;
	renderStates_[gos_State_AlphaMode] = gos_Alpha_OneZero;
	renderStates_[gos_State_TextureAddress] = gos_TextureWrap;
	renderStates_[gos_State_ShadeMode] = gos_ShadeGouraud;
	renderStates_[gos_State_TextureMapBlend] = gos_BlendModulateAlpha;
	renderStates_[gos_State_MipMapBias] = 0;
	renderStates_[gos_State_Fog]= 0;
	renderStates_[gos_State_MonoEnable] = 0;
	renderStates_[gos_State_Culling] = gos_Cull_None;
	renderStates_[gos_State_StencilEnable] = 0;
	renderStates_[gos_State_StencilFunc] = gos_Cmp_Never;
	renderStates_[gos_State_StencilRef] = 0;
	renderStates_[gos_State_StencilMask] = 0xffffffff;
	renderStates_[gos_State_StencilZFail] = gos_Stencil_Keep;
	renderStates_[gos_State_StencilFail] = gos_Stencil_Keep;
	renderStates_[gos_State_StencilPass] = gos_Stencil_Keep;
	renderStates_[gos_State_Multitexture] = gos_Multitexture_None;
	renderStates_[gos_State_Ambient] = 0xffffff;
	renderStates_[gos_State_Lighting] = 0;
	renderStates_[gos_State_NormalizeNormals] = 0;
	renderStates_[gos_State_VertexBlend] = 0;
	renderStates_[gos_State_AlphaToCoverage] = 0;

    applyRenderStates();
    renderStatesStackPointer = -1;
}

void gosRenderer::pushRenderStates()
{
    gosASSERT(renderStatesStackPointer>=-1 && renderStatesStackPointer < RENDER_STATES_STACK_SIZE - 1);
    if(!(renderStatesStackPointer>=-1 && renderStatesStackPointer < RENDER_STATES_STACK_SIZE - 1)) {
        return;
    }

    renderStatesStackPointer++;
    memcpy(&statesStack_[renderStatesStackPointer], &renderStates_, sizeof(renderStates_));
}

void gosRenderer::popRenderStates()
{
    gosASSERT(renderStatesStackPointer>=0 && renderStatesStackPointer < RENDER_STATES_STACK_SIZE);
    
    if(!(renderStatesStackPointer>=0 && renderStatesStackPointer < RENDER_STATES_STACK_SIZE)) {
        return;
    }

    memcpy(&renderStates_, &statesStack_[renderStatesStackPointer], sizeof(renderStates_));
    renderStatesStackPointer--;
}

void gosRenderer::applyRenderStates() {

    drawMerged();

	////////////////////////////////////////////////////////////////////////////////
	if (glCulling_ != (int)renderStates_[gos_State_Culling]) {
		switch (renderStates_[gos_State_Culling]) {
			case gos_Cull_None: glDisable(GL_CULL_FACE); break;
			case gos_Cull_CW:
			case gos_Cull_CCW:
				glEnable(GL_CULL_FACE);
				// by default in OpenGL front face is CCW (could be changed by glFrontFace)
				glCullFace(renderStates_[gos_State_Culling] == gos_Cull_CW ? GL_BACK : GL_FRONT);
				break;
			default: gosASSERT(0 && "Wrong cull face value");
		}
		glCulling_ = renderStates_[gos_State_Culling];
	}
	curStates_[gos_State_Culling] = renderStates_[gos_State_Culling];

	////////////////////////////////////////////////////////////////////////////////

	////////////////////////////////////////////////////////////////////////////////
	// The fog state is a D3D colour, 0xAARRGGBB, so its low byte is blue;
	// the shaders use fog_color.rgb as is (vertex colours get .bgra there).
	// Unswapped, a mission's fog showed with red and blue exchanged: barely
	// visible on stock missions' greys, pink for Omnitech's light blues.
	// (txmmgr.cpp swaps the scene block's fog colour the same way.)
	fog_color_ = uint32_to_vec4(renderStates_[gos_State_Fog]).zyxw();
	curStates_[gos_State_Fog] = renderStates_[gos_State_Fog];

   ////////////////////////////////////////////////////////////////////////////////
   if(glZWrite_ != (int)renderStates_[gos_State_ZWrite]) {
       switch(renderStates_[gos_State_ZWrite]) {
           case 0: glDepthMask(GL_FALSE); break;
           case 1: glDepthMask(GL_TRUE); break;
           default: gosASSERT(0 && "Wrong depth write value");
       }
       glZWrite_ = renderStates_[gos_State_ZWrite];
   }
   curStates_[gos_State_ZWrite] = renderStates_[gos_State_ZWrite];

   ////////////////////////////////////////////////////////////////////////////////
   if(glZCompare_ != (int)renderStates_[gos_State_ZCompare]) {
       if(0 == renderStates_[gos_State_ZCompare]) {
           glDisable(GL_DEPTH_TEST);
       } else {
           glEnable(GL_DEPTH_TEST);
       }
       switch(renderStates_[gos_State_ZCompare]) {
           case 0: glDepthFunc(GL_ALWAYS); break;
           case 1: glDepthFunc(GL_LEQUAL); break;
           case 2: glDepthFunc(GL_LESS); break;
           default: gosASSERT(0 && "Wrong depth test value");
       }
       glZCompare_ = renderStates_[gos_State_ZCompare];
   }
   curStates_[gos_State_ZCompare] = renderStates_[gos_State_ZCompare];

   ////////////////////////////////////////////////////////////////////////////////
   if(glAlphaMode_ != (int)renderStates_[gos_State_AlphaMode]) {
       bool disable_blending = renderStates_[gos_State_AlphaMode] == gos_Alpha_OneZero;
       if(disable_blending) {
           glDisable(GL_BLEND);
       } else {
           glEnable(GL_BLEND);
       }
       switch(renderStates_[gos_State_AlphaMode]) {
           case gos_Alpha_OneZero:          glBlendFunc(GL_ONE, GL_ZERO); break;
           case gos_Alpha_OneOne:           glBlendFunc(GL_ONE, GL_ONE); break;
           case gos_Alpha_AlphaInvAlpha:    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); break;
           case gos_Alpha_OneInvAlpha:      glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
           case gos_Alpha_AlphaOne:         glBlendFunc(GL_SRC_ALPHA, GL_ONE); break;
           default: gosASSERT(0 && "Wrong alpha mode value");
       }
       glAlphaMode_ = renderStates_[gos_State_AlphaMode];
   }
   curStates_[gos_State_AlphaMode] = renderStates_[gos_State_AlphaMode];

   ////////////////////////////////////////////////////////////////////////////////
   if(glAlphaToCoverage_ != (int)renderStates_[gos_State_AlphaToCoverage]) {
       if(renderStates_[gos_State_AlphaToCoverage]) {
           glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
       } else {
           glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
       }
       glAlphaToCoverage_ = renderStates_[gos_State_AlphaToCoverage];
   }
   curStates_[gos_State_AlphaToCoverage] = renderStates_[gos_State_AlphaToCoverage];

   ////////////////////////////////////////////////////////////////////////////////
   #if 0 // now in shaders (this is not supported in CORE OpenGL profile
   bool enable_alpha_test = renderStates_[gos_State_AlphaTest] == 1;
   if(enable_alpha_test) {
       glEnable(GL_ALPHA_TEST);
       glAlphaFunc(GL_NOTEQUAL, 0.0f);
   } else {
       glDisable(GL_ALPHA_TEST);
   }
   #endif
   curStates_[gos_State_AlphaTest] = renderStates_[gos_State_AlphaTest];

   ////////////////////////////////////////////////////////////////////////////////
   TexFilterMode filter = TFM_NONE;
   switch(renderStates_[gos_State_Filter]) {
       case gos_FilterNone: filter = TFM_NEAREST; break;
       case gos_FilterBiLinear : filter = TFM_LINEAR; break;
       case gos_FilterTriLinear: filter = TFM_LNEAR_MIPMAP_LINEAR; break;
   }
   // no mips for now, so ensure no invalid filters used
   //gosASSERT(filter == TFM_NEAREST || filter == TFM_LINEAR);
   // i do not know of any mipmaps that we are using
   if(filter == TFM_LNEAR_MIPMAP_LINEAR)
       filter = TFM_LINEAR;

   // in this case does not necessaily mean, that state was set, because in OpenGL this is binded to texture (unless separate sampler state extension is used, which is not currently)
   curStates_[gos_State_Filter] = renderStates_[gos_State_Filter];
  
   ////////////////////////////////////////////////////////////////////////////////
   TexAddressMode address_mode = 
       renderStates_[gos_State_TextureAddress] == gos_TextureWrap ? TAM_REPEAT : TAM_CLAMP_TO_EDGE;
   // in this case does not necessarily mean, that state was set, because in OpenGL this is binded to texture (unless separate sampler state extension is used, which is not currently)
   curStates_[gos_State_TextureAddress] = renderStates_[gos_State_TextureAddress];

   ////////////////////////////////////////////////////////////////////////////////
   uint32_t tex_states[] = { gos_State_Texture, gos_State_Texture2, gos_State_Texture3 };
   for(int i=0; i<sizeof(tex_states) / sizeof(tex_states[0]); ++i) {
       DWORD gosTextureHandle = renderStates_[tex_states[i]];

       glActiveTexture(GL_TEXTURE0 + i);

       gosTexture* tex = gosTextureHandle == INVALID_TEXTURE_ID ? 0 : this->getTexture(gosTextureHandle);
       if(tex) {
           glBindTexture(GL_TEXTURE_2D, tex->getTextureId());
           tex->applySamplerParams(address_mode, filter);

           gosTextureInfo texinfo;
           tex->getTextureInfo(&texinfo);
           if(renderStates_[gos_State_TextureMapBlend] == gos_BlendDecal && texinfo.format_ == gos_Texture_Alpha)
           {
               PAUSE((""));
           }

       } else {
           glBindTexture(GL_TEXTURE_2D, 0);
       }
       curStates_[tex_states[i]] = gosTextureHandle;
   }

}

void gosRenderer::beginFrame()
{
    glBindVertexArray(gVAO);
    num_draw_calls_ = 0;

    // draw_screen() changes cull face and depth mask outside the renderer
    glCulling_ = glZWrite_ = glZCompare_ = glAlphaMode_ = -1;
}

// Shader hot reload stats every shader file, so it is opt-in:
// MC2_SHADER_HOT_RELOAD=1 while editing shaders.
static bool shaderHotReloadEnabled()
{
    static const bool enabled = []() {
        const char* v = getenv("MC2_SHADER_HOT_RELOAD");
        return v && v[0] == '1' && v[1] == '\0';
    }();
    return enabled;
}

void gosRenderer::endFrame()
{
    if(!shaderHotReloadEnabled())
        return;

    // check for file changes every half second (last_check_time used to never
    // be updated, so after the first 500 ms this ran every frame)
    static uint64_t last_check_time = timing::get_wall_time_ms();
    const uint64_t now = timing::get_wall_time_ms();
    if(now - last_check_time > 500)
    {
        for(int i=0; i< materialList_.size(); ++i)
        {
            materialList_[i]->checkReload();
        }
        last_check_time = now;
    }
}

void gosRenderer::handleEvents()
{
    if(pendingRequest) {

        width_ = reqWidth;
        height_ = reqHeight;

        // x = 1/w; x =2*x - 1;
        // y = 1/h; y= 1- y; y =2*y - 1;
        // z = z;
        projection_ = mat4(2.0f / (float)width_, 0, 0.0f, -1.0f,
                0, -2.0f / (float)height_, 0.0f, 1.0f,
                0, 0, 1.0f, 0.0f,
                0, 0, 0.0f, 1.0f);

        // VR headset: the window only feeds the interface panel, and Android keeps
        // its surface at the headset's size whatever SDL is asked. Asking for the
        // game's size only made SDL report it, so the interface was drawn into an
        // 800x600 corner, blurred over the panel, until Android made a new surface
        // (headset off and on). Keep the surface's size: the projection above still
        // maps the game's screen onto all of it, and the panel keeps the game's
        // shape (gos_xr quadHeight).
        // Android without VR (phones and tablets) is the same: the surface is the
        // whole screen, so the game's screen is scaled onto all of it.
#ifdef __ANDROID__
        const bool keepSurface = true;
#else
        const bool keepSurface = gos_VRHeadset();
#endif
        if(keepSurface || graphics::resize_window(win_h_, width_, height_))
		{
            if(!keepSurface)
                graphics::set_window_fullscreen(win_h_, reqGotoFullscreen);

            Environment.screenWidth = width_;
            Environment.screenHeight = height_;

			graphics::get_drawable_size(win_h_, &Environment.drawableWidth, &Environment.drawableHeight);

        }
        pendingRequest = false;
    }
}

bool gosRenderer::beforeDrawCall()
{
    // the debug tools count draw calls: earlier ones must really have drawn
    if(break_on_draw_call_ || num_draw_calls_to_draw_ != 0)
        drawMerged();

    num_draw_calls_++;
    if(break_draw_call_num_ == num_draw_calls_ && break_on_draw_call_) {
        PAUSE(("Draw call %d break\n", num_draw_calls_ - 1));
    }

    return (num_draw_calls_ > num_draw_calls_to_draw_) && num_draw_calls_to_draw_ != 0;
}

void gosRenderer::afterDrawCall()
{
}

gosRenderMaterial* gosRenderer::selectBasicRenderMaterial(const RenderState& rs) const 
{
	const auto& sh_var = rs[gos_State_Texture]!=0 ?
		materialDB_.find("gos_tex_vertex")->second :
		materialDB_.find("gos_vertex")->second;
    uint32_t flags = rs[gos_State_AlphaTest] ? SHADER_FLAG_INDEX_TO_MASK(gosGLOBAL_SHADER_FLAGS::ALPHA_TEST) : 0;

    if(sh_var.count(flags))
        return sh_var.at(flags);
    else
    {
        STOP(("Trying to get variation which does not exist: shader: %s flags: %d\n", "basic", flags));
        return nullptr;
    }
}

gosRenderMaterial* gosRenderer::selectLightedRenderMaterial(const RenderState& rs) const
{
	const auto& sh_var = rs[gos_State_Texture]!=0 ?
		materialDB_.find("gos_tex_vertex_lighted")->second :
		materialDB_.find("gos_vertex_lighted")->second;
    uint32_t flags = rs[gos_State_AlphaTest] ? SHADER_FLAG_INDEX_TO_MASK(gosGLOBAL_SHADER_FLAGS::ALPHA_TEST) : 0;

    if(sh_var.count(flags))
        return sh_var.at(flags);
    else
    {
        STOP(("Trying to get variation which does not exist: shader: %s flags: %d\n", "lighted", flags));
        return nullptr;
    }
}

// Consecutive draws with the same states become one: most of a frame's quads
// and triangles are effects and interface pieces that share them. The states
// go to GL when a run starts, and it is drawn when anything else needs GL.

void gosRenderer::startMergedDraw(gosMesh* mesh, int num_vertices)
{
    if(merging_ && (merging_ != mesh
                || mesh->getNumVertices() + num_vertices > mesh->getVertexCapacity()
                || memcmp(mergedStates_, renderStates_, sizeof(mergedStates_)) != 0))
        drawMerged();
    if(!merging_) {
        applyRenderStates();
        merging_ = mesh;
        memcpy(mergedStates_, renderStates_, sizeof(mergedStates_));
    }
}

void gosRenderer::drawMerged()
{
    if(!merging_)
        return;
    gosMesh* mesh = merging_;
    merging_ = nullptr;

    gosRenderMaterial* mat = selectBasicRenderMaterial(curStates_);
    gosASSERT(mat);

    mat->setTransform(projection_);
    mat->setFogColor(fog_color_);
    mesh->draw(mat);
    mesh->rewind();
}

void gosRenderer::drawQuads(gos_VERTEX* vertices, int count) {
    gosASSERT(vertices);

    if(beforeDrawCall()) return;

    int num_quads = count / 4;
    int num_vertices = num_quads * 6;

    startMergedDraw(quads_, num_vertices);

    gosASSERT(quads_->getNumVertices() + num_vertices <= quads_->getVertexCapacity());
    for(int i=0; i<count;i+=4) {

        quads_->addVertices(vertices + i + 0, 1);
        quads_->addVertices(vertices + i + 1, 1);
        quads_->addVertices(vertices + i + 2, 1);

        quads_->addVertices(vertices + i + 0, 1);
        quads_->addVertices(vertices + i + 2, 1);
        quads_->addVertices(vertices + i + 3, 1);
    }

    afterDrawCall();
}

void gosRenderer::drawLines(gos_VERTEX* vertices, int count) {
    gosASSERT(vertices);

    if(beforeDrawCall()) return;

    if(lines_->getNumVertices() + count > lines_->getVertexCapacity()) {
        applyRenderStates();
        basic_material_->setTransform(projection_);
        basic_material_->setFogColor(fog_color_);
        lines_->draw(basic_material_);
        lines_->rewind();
    }

    gosASSERT(lines_->getNumVertices() + count <= lines_->getVertexCapacity());
    lines_->addVertices(vertices, count);

    // for now draw anyway because no render state saved for draw calls
    applyRenderStates();
    basic_material_->setTransform(projection_);
    basic_material_->setFogColor(fog_color_);
    lines_->draw(basic_material_);
    lines_->rewind();

    afterDrawCall();
}

void gosRenderer::drawPoints(gos_VERTEX* vertices, int count) {
    gosASSERT(vertices);

    if(beforeDrawCall()) return;

    if(points_->getNumVertices() + count > points_->getVertexCapacity()) {
        applyRenderStates();
        basic_material_->setTransform(projection_);
		basic_material_->setFogColor(fog_color_);
        points_->draw(basic_material_);
        points_->rewind();
    } 

    gosASSERT(points_->getNumVertices() + count <= points_->getVertexCapacity());
    points_->addVertices(vertices, count);

    // for now draw anyway because no render state saved for draw calls
    applyRenderStates();
    points_->draw(basic_material_);
    points_->rewind();

    afterDrawCall();
}

void gosRenderer::drawTris(gos_VERTEX* vertices, int count) {
    gosASSERT(vertices);

    gosASSERT((count % 3) == 0);

    if(beforeDrawCall()) return;

    startMergedDraw(tris_, count);

    gosASSERT(tris_->getNumVertices() + count <= tris_->getVertexCapacity());
    tris_->addVertices(vertices, count);

    afterDrawCall();
}

void gosRenderer::drawIndexedTris(gos_VERTEX* vertices, int num_vertices, WORD* indices, int num_indices) {
    gosASSERT(vertices && indices);

    gosASSERT((num_indices % 3) == 0);

    if(beforeDrawCall()) return;

    bool not_enough_vertices = indexed_tris_->getNumVertices() + num_vertices > indexed_tris_->getVertexCapacity();
    bool not_enough_indices = indexed_tris_->getNumIndices() + num_indices > indexed_tris_->getIndexCapacity();
    if(not_enough_vertices || not_enough_indices){
        applyRenderStates();

        gosRenderMaterial* mat = selectBasicRenderMaterial(curStates_);
        gosASSERT(mat);

        mat->setTransform(projection_);
		mat->setFogColor(fog_color_);
        indexed_tris_->drawIndexed(mat);
        indexed_tris_->rewind();
    } 

    gosASSERT(indexed_tris_->getNumVertices() + num_vertices <= indexed_tris_->getVertexCapacity());
    gosASSERT(indexed_tris_->getNumIndices() + num_indices <= indexed_tris_->getIndexCapacity());
    indexed_tris_->addVertices(vertices, num_vertices);
    indexed_tris_->addIndices(indices, num_indices);

    // for now draw anyway because no render state saved for draw calls
    applyRenderStates();

    gosRenderMaterial* mat = selectBasicRenderMaterial(curStates_);
    gosASSERT(mat);

    mat->setTransform(projection_);
    mat->setFogColor(fog_color_);
    indexed_tris_->drawIndexed(mat);
    indexed_tris_->rewind();

    afterDrawCall();
}

void gosRenderer::drawIndexedTris(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl, const float* mvp)
{
    gosASSERT(ib && vb && mvp);
    gosASSERT((ib->count_ % 3) == 0);

    if(beforeDrawCall()) return;

    applyRenderStates();

    gosRenderMaterial* mat = selectLightedRenderMaterial(curStates_);
    gosASSERT(mat);

	mat4 transform(	mvp[0], mvp[1], mvp[2], mvp[3], 
					mvp[4], mvp[5], mvp[6], mvp[7],
					mvp[8], mvp[9], mvp[10], mvp[11],
					mvp[12], mvp[13], mvp[14], mvp[15]);

	vec4 vp = g_gos_renderer->getRenderViewport();

	mat->getShader()->setFloat4("vp", vp);
	mat->getShader()->setMat4("projection_", projection_);

    mat->setTransform(transform);
    //mat->setFogColor(fog_color_);

	gosMesh::drawIndexed(ib, vb, vdecl, mat);

    afterDrawCall();
}

void gosRenderer::drawIndexedTris(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl)
{
    gosASSERT(ib && vb);
    gosASSERT((ib->count_ % 3) == 0);

    if(beforeDrawCall()) return;

    applyRenderStates();

	// maybe getCurMaterial->set.... to not set it from outer code?
	//vec4 vp = g_gos_renderer->getRenderViewport();
	//mat->getShader()->setFloat4("vp", vp);
	//mat->getShader()->setMat4("projection_", projection_);

	gosMesh::drawIndexed(ib, vb, vdecl);

    afterDrawCall();
}

void gosRenderer::drawBatched(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl)
{
    gosASSERT(ib && vb);
    gosASSERT((ib->count_ % 3) == 0);

    if(beforeDrawCall()) return;

    gosMesh::drawBatched(ib, vb, vdecl);

    afterDrawCall();
}

static int get_next_break(const char* text) {
    const char* start = text;
    do {
        char c = *text;
        if(c==' ' || c=='\n')
            return (int32_t)(text - start);
    } while(*text++);

    return (int32_t)(text - start - 1);
}

int findTextBreak(const char* text, const int count, const gosFont* font, const int region_width, int* out_str_width) {

    int width = 0;
    int pos = 0;

    int space_adv = font->getCharAdvance(' ');

    while(text[pos]) {

        int break_pos = get_next_break(text + pos);

        int cur_width = 0;
        int bp = 0;
        while(bp < break_pos) {
            // zhUtf8Next() advances the offset itself (pos += 1..4), so the
            // cursor must start at 0.  Starting it at 1 made every step 4
            // bytes instead of 3 for CJK, mis-decoding the rest of the run
            // and under-reporting the width (centring then pushed the text
            // off the right edge).
            int step = 0;
            uint32_t cp = zhUtf8Next(text + pos + bp, break_pos - bp, step);
            cur_width += font->getCharAdvance((int)cp);
            bp += step;
        }

        // if next possible break will not fit, then return now
        if(width + cur_width >= region_width) {

            if(pos == 0) { // single word does not fit: return whole line (stock behaviour)
                width = cur_width;
                pos = break_pos;
            }
            break;
        } else {
            width += cur_width;
            pos += break_pos;

            if(text[pos] == '\n') {
                pos++;
                break;
            }

            if(text[pos] == ' ') {
                width += space_adv;
                pos++;
            }
        }
    }

    if(out_str_width)
        *out_str_width = width;
    return pos;
}
// returnes num lines in text which should be wrapped in region_width
int calcTextHeight(const char* text, const int count, const gosFont* font, int region_width)
{
    int pos = 0;
    int num_lines = 0;
    while(pos < count) {

        int num_chars = findTextBreak(text + pos, count - pos, font, region_width, NULL);
        // ZH_PATCH: findTextBreak can return 0 for an over-wide leading word
        // / empty break; without progress this loop never ends.  Advance one
        // UTF-8 codepoint so wrapping always terminates.
        if(num_chars <= 0) {
            int step = 0;
            zhUtf8Next(text + pos, count - pos, step);
            pos += step > 0 ? step : 1;
        } else {
            pos += num_chars;
        }
        num_lines++;
    }
    return num_lines;
}

void addCharacter(gosMesh* text_, const float u, const float v, const float u2, const float v2, const float x, const float y, const float x2, const float y2) {

    gos_VERTEX tr, tl, br, bl;
    // every field set: these are copied whole into the vertex buffer (gos_text.vert
    // ignores rhw, but it was left uninitialised)

    tl.x = x;
    tl.y = y;
    tl.z = 0;
    tl.rhw = 1.0f;
    tl.u = u;
    tl.v = v;
    tl.argb = 0xffffffff;
    tl.frgb = 0xff000000;

    tr.x = x2;
    tr.y = y;
    tr.z = 0;
    tr.rhw = 1.0f;
    tr.u = u2;
    tr.v = v;
    tr.argb = 0xffffffff;
    tr.frgb = 0xff000000;

    bl.x = x;
    bl.y = y2;
    bl.z = 0;
    bl.rhw = 1.0f;
    bl.u = u;
    bl.v = v2;
    bl.argb = 0xffffffff;
    bl.frgb = 0xff000000;

    br.x = x2;
    br.y = y2;
    br.z = 0;
    br.rhw = 1.0f;
    br.u = u2;
    br.v = v2;
    br.argb = 0xffffffff;
    br.frgb = 0xff000000;

    text_->addVertices(&tl, 1);
    text_->addVertices(&tr, 1);
    text_->addVertices(&bl, 1);

    text_->addVertices(&tr, 1);
    text_->addVertices(&br, 1);
    text_->addVertices(&bl, 1);

}

void gosRenderer::drawText(const char* text) {
    gosASSERT(text);

    if(beforeDrawCall()) return;

    const int count = (int)strlen(text);  
/*
    if(text_->getNumVertices() + count > text_->getCapacity()) {
        applyRenderStates();
        gosRenderMaterial* mat = 
            curStates_[gos_State_Texture]!=0 ? basic_tex_material_ : basic_material_;
        text_->draw(mat);
        text_->rewind();
    } 
*/

    // TODO: take text region into account!!!!
    
    gosASSERT(text_->getNumVertices() + 6 * zhUtf8Count(text, count) <= text_->getVertexCapacity());

    int ix, iy;
    getTextPos(ix, iy);
	float x = (float)ix + curTextFracX_, y = (float)iy + curTextFracY_;
    // ZH_PATCH: TTF ink sits a couple of pixels lower in the button rect than
    // the stock baked bitmap font.  Small global nudge; overridable at runtime.
    {
        static int zh_offx = 0, zh_offy = -1;
        static bool zh_off_init = false;
        if(!zh_off_init) {
            zh_off_init = true;
            const char* sx = getenv("MC2_ZH_OFFX");
            const char* sy = getenv("MC2_ZH_OFFY");
            if(sx && *sx) zh_offx = atoi(sx);
            if(sy && *sy) zh_offy = atoi(sy);
        }
        x += (float)zh_offx;
        y += (float)zh_offy;
    }
    const float start_x = x;
    // 1 outside an eye: the same quads as ever
    const float scale_x = eyeTextScaleX_ > 0.0f ? eyeTextScaleX_ : 1.0f;
    const float scale_y = eyeTextScaleX_ > 0.0f ? eyeTextScaleY_ : 1.0f;

    const gosTextAttribs& ta = g_gos_renderer->getTextAttributes();
    const gosFont* font = ta.FontHandle;

    const DWORD tex_id = font->getTextureId();
    if(tex_id == INVALID_TEXTURE_ID) // font texture failed to load
        return;
    const gosTexture* tex = getTexture(tex_id);
    gosTextureInfo ti;
    tex->getTextureInfo(&ti);
    const float oo_tex_width = 1.0f / (float)ti.width_;
    const float oo_tex_height = 1.0f / (float)ti.height_;
    
    const int font_height = font->getMaxCharHeight();
    const int font_ascent = font->getFontAscent();

    int region_width = getTextRegionWidth();
    const int region_height = getTextRegionHeight();

    // ZH_PATCH: the stock legal-text object is laid out for a wider frame than
    // the one MC2 actually renders at, so its right edge (left + width) can sit
    // outside the logical framebuffer.  Centring inside such a region pushes
    // the string past the right edge of the screen.  Clamp the region to the
    // framebuffer when it overflows (keeps the same left edge, so nothing but
    // over-wide regions is affected).
    if(width_ > 0 && curTextLeft_ + region_width > width_) {
        const int clamped = width_ - curTextLeft_;
        if(clamped >= 64)
            region_width = clamped;
    }

    const int num_lines = calcTextHeight(text, count, font, region_width);

    if(ta.WrapType == 3) { // center in Y direction as well
        y += (region_height - num_lines * font_height) / 2;
    }
   
    int pos = 0;
    int str_width = 0;
    while(pos < count) {

        x = start_x;    
        int num_chars = findTextBreak(text + pos, count - pos, font, region_width, &str_width);
        // ZH_PATCH: guarantee forward progress (see calcTextHeight).
        if(num_chars <= 0) {
            int step = 0;
            zhUtf8Next(text + pos, count - pos, step);
            num_chars = step > 0 ? step : 1;
        }


        // WrapType		- 0=Left aligned, 1=Right aligned, 2=Centered, 3=Centered in region (X and Y)
        switch(ta.WrapType) {
            case 0: break;
            case 1: x += region_width - str_width; break;
            case 2: x += (region_width - str_width) / 2; break;
            case 3: // see vertical centering above
                    x += (region_width - str_width) / 2;
                    break;
        }

        int char_byte = 0;
        while(char_byte < num_chars) {

            const uint32_t cp = zhUtf8Next(text + pos, num_chars, char_byte);

            // ZH_PATCH (V7): findTextBreak includes the trailing '\n' in the
            // returned byte span (it does pos++ past the newline).  Drawing
            // that raw control char asks glyphIndex() for cp=10/13, which is
            // not in cp_map_ and now falls back to U+FFFD -> a visible box at
            // the end of every wrapped line / blank paragraph.  Never draw
            // control chars: consume them (char_byte already advanced) but
            // emit no quad and no advance.
            if(cp < 32)
                continue;

            const gosGlyphMetrics& gm = font->getGlyphMetrics((int)cp);
            const int zh_ss = font->getSuperSample();
            int char_off_x = gm.minx;
            int char_off_y = font_ascent - gm.maxy;
            int char_w = gm.maxx - gm.minx;
            int char_h = gm.maxy - gm.miny;

            // The glyph metrics are logical pixels; the atlas holds zh_ss
            // texels per logical pixel, so the sampled region scales up while
            // the quad keeps its logical size (that is the supersampling).
            uint32_t iu0 = gm.u + (uint32_t)(char_off_x * zh_ss);
            uint32_t iv0 = gm.v + (uint32_t)(char_off_y * zh_ss);
            uint32_t iu1 = iu0 + (uint32_t)(char_w * zh_ss);
            uint32_t iv1 = iv0 + (uint32_t)(char_h * zh_ss);

            float u0 = (float)iu0 * oo_tex_width;
            float v0 = (float)iv0 * oo_tex_height;
            float u1 = (float)iu1 * oo_tex_width;
            float v1 = (float)iv1 * oo_tex_height;

            addCharacter(text_, u0, v0, u1, v1, (float)(x + char_off_x * scale_x), (float)(y + char_off_y * scale_y), (float)(x + (char_off_x + char_w) * scale_x), (float)(y + (char_off_y + char_h) * scale_y));

            x += font->getCharAdvance((int)cp) * scale_x;
        }
        y += font_height * scale_y;
        pos += num_chars;
    }
    // FIXME: save states before messing with it, because user code can set its ow and does not know that something was changed by us
    
    int prev_texture = getRenderState(gos_State_Texture);
    
    // All states are set by client code
    // so we only set font texture
    setRenderState(gos_State_Texture, tex_id);
    // in an eye the glyphs fall between its pixels and move under them: the
    // nearest texel changes from frame to frame and the letters flicker.
    // A supersampled atlas must also be filtered: nearest-neighbour only
    // decimates it (dropped strokes), bilinear averages it back to shape.
    setRenderState(gos_State_Filter,
                   (eyeTextScaleX_ > 0.0f || font->getSuperSample() > 1)
                   ? gos_FilterBiLinear : gos_FilterNone);

    // for now draw anyway because no render state saved for draw calls
    applyRenderStates();
    gosRenderMaterial* mat = text_material_;

    //ta.Foreground
    vec4 fg;
    fg.x = (float)((ta.Foreground & 0xFF0000) >> 16);
    fg.y = (float)((ta.Foreground & 0xFF00) >> 8);
    fg.z = (float)(ta.Foreground & 0xFF);
    fg.w = 255.0f;//(ta.Foreground & 0xFF000000) >> 24;
    fg = fg / 255.0f;
    mat->getShader()->setFloat4(s_Foreground, fg);
    //ta.Size 
    //ta.WordWrap 
    //ta.Proportional
    //ta.Bold
    //ta.Italic
    //ta.WrapType
    //ta.DisableEmbeddedCodes

    mat->setTransform(projection_);
    mat->setFogColor(fog_color_);
    text_->draw(mat);
    text_->rewind();

    setRenderState(gos_State_Texture, prev_texture);
    // as outside an eye: what is drawn next may not set its own
    setRenderState(gos_State_Filter, gos_FilterNone);

    afterDrawCall();
}

void gosRenderer::flush()
{
}


void gos_DestroyWindow() {
    graphics::destroy_window(g_win_h);
}

HGOSWINDOW gos_CreateWindow(int w, int h, int bpp, int display) {
    g_win_h = graphics::create_window("mc2", w, h, bpp, display);
    // no display, say: create_window has logged why, and the callers end the game
    if(!g_win_h)
        return nullptr;

#if defined(__ANDROID__) && !defined(MC2_OPENXR)
    // a phone or tablet: the whole screen, with the status and navigation
    // bars hidden (SDL's immersive mode). The game's own fullscreen setting
    // is never applied here, as the window keeps Android's surface.
    graphics::set_window_fullscreen(g_win_h, true);
#endif

    Environment.displayIndex = display;
    graphics::get_window_size(g_win_h, &Environment.screenWidth, &Environment.screenHeight);

    return g_win_h;
}

HGOSWINDOW gos_GetWindow() {
    return g_win_h;
}

// GL debug output is core in desktop GL 4.3 but only an extension on GLES 3.1
#ifndef MC2_GLES
static const char* getStringForType(GLenum type)
{
	switch (type)
	{
	case GL_DEBUG_TYPE_ERROR: return "DEBUG_TYPE_ERROR";
	case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: return "DEBUG_TYPE_DEPRECATED_BEHAVIOR";
	case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR: return "DEBUG_TYPE_UNDEFINED_BEHAVIOR";
	case GL_DEBUG_TYPE_PERFORMANCE: return "DEBUG_TYPE_PERFORMANCE";
	case GL_DEBUG_TYPE_PORTABILITY: return "DEBUG_TYPE_PORTABILITY";
	case GL_DEBUG_TYPE_MARKER: return "DEBUG_TYPE_MARKER";
	case GL_DEBUG_TYPE_PUSH_GROUP: return "DEBUG_TYPE_PUSH_GROUP";
	case GL_DEBUG_TYPE_POP_GROUP: return "DEBUG_TYPE_POP_GROUP";
	case GL_DEBUG_TYPE_OTHER: return "DEBUG_TYPE_OTHER";
	default: return "(undefined)";
	}
}

static const char* getStringForSource(GLenum type)
{
	switch (type)
	{
	case GL_DEBUG_SOURCE_API: return "DEBUG_SOURCE_API";
	case GL_DEBUG_SOURCE_SHADER_COMPILER: return "DEBUG_SOURCE_SHADER_COMPILER";
	case GL_DEBUG_SOURCE_WINDOW_SYSTEM: return "DEBUG_SOURCE_WINDOW_SYSTEM";
	case GL_DEBUG_SOURCE_THIRD_PARTY: return "DEBUG_SOURCE_THIRD_PARTY";
	case GL_DEBUG_SOURCE_APPLICATION: return "DEBUG_SOURCE_APPLICATION";
	case GL_DEBUG_SOURCE_OTHER: return "DEBUG_SOURCE_OTHER";
	default: return "(undefined)";
	}
}

static const char* getStringForSeverity(GLenum type)
{
	switch (type)
	{
	case GL_DEBUG_SEVERITY_HIGH: return "DEBUG_SEVERITY_HIGH";
	case GL_DEBUG_SEVERITY_MEDIUM: return "DEBUG_SEVERITY_MEDIUM";
	case GL_DEBUG_SEVERITY_LOW: return "DEBUG_SEVERITY_LOW";
	case GL_DEBUG_SEVERITY_NOTIFICATION: return "DEBUG_SEVERITY_NOTIFICATION";
	default: return "(undefined)";
	}
}
//typedef void (GLAPIENTRY *GLDEBUGPROCARB)(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar* message, const void* userParam);
#ifdef PLATFORM_WINDOWS
static void GLAPIENTRY OpenGLDebugLog(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar* message, const void* userParam)
#else
static void GLAPIENTRY OpenGLDebugLog(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar* message, GLvoid* userParam)
#endif
{
	if (severity != GL_DEBUG_SEVERITY_NOTIFICATION && severity != GL_DEBUG_SEVERITY_LOW)
	{
		printf("Type: %s; Source: %s; ID: %d; Severity : %s\n",
			getStringForType(type),
			getStringForSource(source),
			id,
			getStringForSeverity(severity)
		);
		printf("Message : %s\n", message);
	}
}
#endif // MC2_GLES

// Builds the header (#version, extensions, default precisions) prepended to
// every shader, from the GLSL version the current context reports.
static bool buildShaderHeader(const char* glsl_version)
{
#ifdef MC2_GLES
    // "OpenGL ES GLSL ES 3.10 ..."; layout(binding=) on uniform blocks needs 3.10
    int glsl_maj = 0, glsl_min = 0;
    const char* num = glsl_version ? strpbrk(glsl_version, "0123456789") : nullptr;
    if(!num || sscanf(num, "%d.%d", &glsl_maj, &glsl_min) != 2 || glsl_maj*100 + glsl_min < 310) {
        SPEW(("GRAPHICS", "Minimum required GLSL version is 3.10 ES, current: %s\n", glsl_version));
        return false;
    }
    g_shader_header =
        "#version 310 es\n"
        "precision highp float;\n"
        "precision highp int;\n"
        "precision highp sampler2DArray;\n"
        "precision highp sampler3D;\n"
        "precision highp sampler2DShadow;\n";
#else
    int glsl_maj = 0, glsl_min = 0;
    sscanf(glsl_version, "%d.%d", &glsl_maj, &glsl_min);
    const int ver = glsl_maj*100 + glsl_min;
    if(ver >= 420) {
        g_shader_header = "#version 420\n";
    } else if(ver >= 330 && glewIsSupported("GL_ARB_shading_language_420pack")) {
        // e.g. WSLg's D3D12 driver (GL 4.1): 420pack provides layout(binding=)
        char buf[64];
        snprintf(buf, sizeof(buf), "#version %d\n", ver);
        g_shader_header = buf;
        g_shader_header += "#extension GL_ARB_shading_language_420pack : require\n";
    } else if(ver >= 330) {
        // macOS (GL 4.1, no 420pack): no layout(binding=); the shaders drop
        // it under this define and the engine binds the uniform blocks by
        // name (gos_SetRenderMaterialUniformBlockBindingPoint)
        char buf[64];
        snprintf(buf, sizeof(buf), "#version %d\n", ver);
        g_shader_header = buf;
        g_shader_header += "#define MC2_NO_LAYOUT_BINDING 1\n";
    } else {
        SPEW(("GRAPHICS", "Need GLSL 3.30 or later, current: %s\n", glsl_version));
        return false;
    }
#endif
    SPEW(("GRAPHICS", "Shader header: %s\n", g_shader_header.c_str()));
    return true;
}

bool gos_CreateRenderer(HGOSWINDOW win, int w, int h) {

    gosASSERT(win);

    graphics::RenderContextHandle ctx = graphics::init_render_context(win);
    if(!ctx)
        return false;
    // the VR render paths on a desktop (gos_IsVR): mipmaps too, as the
    // headset build has them, so what they do to alpha textures shows here
    if(getenv("MC2_VR_PATHS") && getenv("MC2_VR_PATHS")[0] == '1')
        setGenerateMipmaps(true);

    graphics::make_current_context(ctx);

#ifdef MC2_GLES
    SPEW(("GRAPHICS", "Status: Using OpenGL ES %s\n", (const char*)glGetString(GL_VERSION)));
#else
    GLenum err = glewInit();
    if (GLEW_OK != err)
    {
        SPEW(("GLEW", "Error: %s\n", glewGetErrorString(err)));
        return false;
    }
    // glewInit() queries glGetString(GL_EXTENSIONS), which a core profile
    // rejects with GL_INVALID_ENUM; clear it so the first CHECK_GL_ERROR
    // does not report it against unrelated code.
    while(glGetError() != GL_NO_ERROR) {}

	// macOS (GL 4.1) has no debug output: these entry points are NULL there
	if(GLEW_ARB_debug_output) {
		glEnable(GL_DEBUG_OUTPUT);
		glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
		//glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 76, 1, "My debug group");
		glDebugMessageControlARB(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, NULL, GL_TRUE);
		glDebugMessageCallbackARB((GLDEBUGPROC)&OpenGLDebugLog, NULL);
	}

    SPEW(("GRAPHICS", "Status: Using GLEW %s\n", glewGetString(GLEW_VERSION)));
    //if ((!GLEW_ARB_vertex_program || !GLEW_ARB_fragment_program))
    //{
     //   SPEW(("GRAPHICS", "No shader program support\n"));
      //  return 1;
    //}

    if(!glewIsSupported("GL_VERSION_3_0")) {
        SPEW(("GRAPHICS", "Minimum required OpenGL version is 3.0\n"));
        return false;
    }
#endif // MC2_GLES

    const char* glsl_version = (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION);
    SPEW(("GRAPHICS", "GLSL version supported: %s\n", glsl_version));

    if(!buildShaderHeader(glsl_version))
        return false;

    g_gos_renderer = new gosRenderer(ctx, win, w, h);
    g_gos_renderer->init();

    return true;
}

graphics::RenderContextHandle gos_GetRenderContext() {
    gosASSERT(g_gos_renderer);
    return g_gos_renderer->getRenderContextHandle();
}

void gos_DestroyRenderer() {

    graphics::RenderContextHandle ctx = g_gos_renderer->getRenderContextHandle();

    g_gos_renderer->destroy();
    delete g_gos_renderer;

    graphics::destroy_render_context(ctx);

}

void gos_RendererBeginFrame() {
    gosASSERT(g_gos_renderer);
    g_gos_renderer->beginFrame();
}

void gos_RendererEndFrame() {
    gosASSERT(g_gos_renderer);
    g_gos_renderer->drawMerged();
    g_gos_renderer->endFrame();
}

void gos_RendererHandleEvents() {
    gosASSERT(g_gos_renderer);
    g_gos_renderer->handleEvents();
}


gosFont::~gosFont()
{
    if(tex_id_ != INVALID_TEXTURE_ID)
        gos_GetRenderer()->deleteTexture(tex_id_);

    delete[] gi_.glyphs_;
    delete[] font_name_;
    delete[] font_id_;
}

////////////////////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////////////////////
// ZH_PATCH: generate the CJK atlas at runtime with SDL_ttf.
// The renderer works with a single alpha atlas per font, so rather than adding a
// second texture (which would force drawText to flush/split every mixed line),
// we rasterise ASCII + every codepoint used by the dictionary into one atlas
// and hand it to the existing gosTexture pipeline as an in-memory TGA.
static const int ZH_CELL = 32;
static const int ZH_COLS = 64;

static void zhTextToCodepoints(const char* text, int len, std::set<uint32_t>& out)
{
    // zhUtf8Next advances i itself; adding an extra step here skipped bytes,
    // so many dictionary codepoints never reached the atlas and fell back to
    // glyph 0 (wrong size / wrong height / broken centering).
    for(int i = 0; i < len; ) {
        uint32_t cp = zhUtf8Next(text, len, i);
        if(cp > 127)
            out.insert(cp);
    }
}

static void zhScanTableFile(const char* path, std::set<uint32_t>& out)
{
    FILE* f = fopen(path, "rb");
    if(!f)
        return;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if(len > 0 && len <= 16 * 1024 * 1024) {
        std::vector<char> buf((size_t)len);
        if(fread(&buf[0], 1, (size_t)len, f) == (size_t)len)
            zhTextToCodepoints(&buf[0], (int)len, out);
    }
    fclose(f);
}

static void zhCollectDictionaryCodepoints(std::set<uint32_t>& out)
{
    for(int c = 32; c < 127; ++c)
        out.insert((uint32_t)c);
    // Always include the replacement character so malformed UTF-8 produces a
    // visible '?' box instead of a blank glyph.
    out.insert(0xFFFD);

    // ZH_PATCH: the two dictionaries are not subsets of each other.  zh_tw.txt
    // has ~670 Hanzi that zh_cn.txt lacks (e.g. 內/彈/藥/員/運/輸/機/擊/際/
    // 興/與/滅/強/體) and the CN table has ~636 that TW lacks.  Some game data
    // strings (mechlopedia weapon/unit names) stay Traditional even when the
    // player runs the Simplified build, so a CN-only atlas leaves those
    // codepoints unmapped.  glyphIndex returns -1 for unmapped codepoints and
    // the glyph is simply not drawn -- "large-scale missing characters".
    // Build the atlas from the UNION of both tables so either launcher renders
    // every string the game can produce.  MC2_ZH_FILE still selects which
    // table supplies the *text*; it only no longer limits the glyph coverage.
    const char* active = getenv("MC2_ZH_FILE");
    if(active && *active)
        zhScanTableFile(active, out);
    else {
        const char* lang = getenv("MC2_ZH");
        bool tw = lang && (strcmp(lang, "tw") == 0 || strcmp(lang, "zh-tw") == 0);
        zhScanTableFile(tw ? "zh_tw.txt" : "zh_cn.txt", out);
    }
    // Always add the other table's codepoints for full glyph coverage.
    zhScanTableFile("zh_cn.txt", out);
    zhScanTableFile("zh_tw.txt", out);
}

static void zhEncodeUtf8(uint32_t cp, char* out, int& len)
{
    if(cp < 0x80) { out[0] = (char)cp; len = 1; }
    else if(cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        len = 2;
    } else if(cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        len = 3;
    } else {
        out[0] = (char)(0xF0 | (cp >> 18));
        out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[3] = (char)(0x80 | (cp & 0x3F));
        len = 4;
    }
    out[len] = '\0';
}

static bool zhBuildRuntimeAtlas(const char* ttfPath, int fontPx,
                                const std::set<uint32_t>& cps,
                                std::vector<unsigned char>& tga,
                                gosGlyphInfo& gi)
{
    if(!TTF_WasInit() && TTF_Init() != 0)
        return false;

    // ZH_PATCH: supersample.  The game renders into an 800x600 logical frame
    // that is then stretched to the real window (1920 wide => 2.4x).  A 12px
    // CJK bitmap magnified 2.4x is mushy, so rasterise at fontPx*ss and let
    // the GPU shrink it instead.  ss is capped by the atlas cell size.
    int ss = (ZH_CELL - 2) / (fontPx > 0 ? fontPx : 1);
    if(ss < 1) ss = 1;
    const char* ss_env = getenv("MC2_ZH_SS");
    if(ss_env && *ss_env) {
        int v = atoi(ss_env);
        if(v >= 1 && v <= 4) ss = v;
    }
    if(ss * fontPx > ZH_CELL - 2) ss = 1;

    TTF_Font* font = TTF_OpenFont(ttfPath, fontPx * ss);
    if(!font) {
        fprintf(stderr, "ZH: TTF_OpenFont failed: %s\n", ttfPath);
        return false;
    }
    // Supersampling already averages the outline; grid-fitting would snap the
    // strokes back onto integer pixels and undo the benefit.
    if(ss > 1)
        TTF_SetFontHinting(font, TTF_HINTING_NONE);

    const int ascii_count = 95;                 // 32..126
    const int extra = (int)cps.size() - ascii_count;
    if(extra < 0) { TTF_CloseFont(font); return false; }
    const int total = ascii_count + extra;
    const int rows = (total + ZH_COLS - 1) / ZH_COLS;
    const int W = ZH_COLS * ZH_CELL;
    const int H = rows * ZH_CELL;
    std::vector<unsigned char> pixels((size_t)W * H * 4, 0);

    gi = gosGlyphInfo();
    gi.glyphs_ = new gosGlyphMetrics[total];
    memset(gi.glyphs_, 0, sizeof(gosGlyphMetrics) * total);
    gi.num_glyphs_ = total;
    gi.start_glyph_ = 32;
    gi.super_sample_ = (uint32_t)ss;
    // Match the stock font metric convention: ascent is the distance from the
    // line top to the baseline, line_skip the per-line Y advance. Original
    // arial8 = (ascent 9, skip 11) at 8px, so keep the same +1 / +3 offsets.
    gi.max_advance_ = fontPx + 2;
    gi.font_ascent_ = fontPx + 1;
    gi.font_line_skip_ = fontPx + 3;

    std::set<uint32_t>::const_iterator it = cps.begin();
    const SDL_Color white = {255, 255, 255, 255};
    for(int slot = 0; slot < total; ++slot) {
        uint32_t cp;
        if(slot < ascii_count) {
            cp = (uint32_t)(32 + slot);
        } else {
            while(it != cps.end() && *it < 127) ++it;
            if(it == cps.end()) { cp = 0xFFFD; }
            else { cp = *it; ++it; }
        }

        char utf8[5];
        int u8len = 0;
        zhEncodeUtf8(cp, utf8, u8len);
        SDL_Surface* s = TTF_RenderUTF8_Blended(font, utf8, white);

        int ink_x0 = 0, ink_y0 = 0, ink_w = 0, ink_h = 0;   // in supersampled texels
        if(s) {
            // Crop to the real ink box. TTF_RenderUTF8_Blended includes the
            // font's top bearing, so using s->w/s->h as the glyph box pushes
            // every line down and makes CJK look thin.
            int x0 = s->w, y0 = s->h, x1 = -1, y1 = -1;
            const unsigned char* base = (const unsigned char*)s->pixels;
            for(int y = 0; y < s->h; ++y) {
                for(int x = 0; x < s->w; ++x) {
                    Uint32 px = *(const Uint32*)(base + (size_t)y * s->pitch + (size_t)x * 4);
                    Uint8 rr, gg, bb, aa;
                    SDL_GetRGBA(px, s->format, &rr, &gg, &bb, &aa);
                    if(aa > 8) {
                        if(x < x0) x0 = x;
                        if(x > x1) x1 = x;
                        if(y < y0) y0 = y;
                        if(y > y1) y1 = y;
                    }
                }
            }
            if(x1 >= x0 && y1 >= y0) {
                ink_x0 = x0;
                ink_y0 = y0;
                ink_w = x1 - x0 + 1;
                ink_h = y1 - y0 + 1;
            }
        }

        // Logical (on-screen) ink size.  The atlas holds ss texels per logical
        // pixel, so every logical metric below is derived by dividing by ss.
        const int ink_lw = (ink_w + ss - 1) / ss;
        const int ink_lh = (ink_h + ss - 1) / ss;

        const int cell_x = (slot % ZH_COLS) * ZH_CELL;
        const int cell_y = (slot / ZH_COLS) * ZH_CELL;

        int adv_ss = 0;
        if(TTF_GlyphMetrics(font, (Uint16)cp, NULL, NULL, NULL, NULL, &adv_ss) != 0 || adv_ss <= 0)
            adv_ss = ink_w > 0 ? ink_w : fontPx / 3 * ss;
        int adv = (adv_ss + ss / 2) / ss;
        if(adv <= 0) adv = 1;

        // All CJK glyphs share one box: fixed advance and fixed ink size, with
        // the rendered ink centred inside it.  Using each glyph's own ink bbox
        // made narrow glyphs (役) render small and tall ones (戏) render high.
        int box_w = ink_lw, box_h = ink_lh;
        bool is_cjk = (cp > 127);
        if(is_cjk) {
            box_w = fontPx;      // full-width em box
            box_h = fontPx;
            adv = fontPx;        // uniform advance -> uniform centering
        }
        if(box_w < 1) box_w = 1;
        if(box_h < 1) box_h = 1;
        if(box_w > ZH_CELL - 2) box_w = ZH_CELL - 2;
        if(box_h > ZH_CELL - 2) box_h = ZH_CELL - 2;

        // Texel footprint of that logical box in the atlas.
        const int tex_w = box_w * ss;
        const int tex_h = box_h * ss;
        const int put_x = (tex_w - ink_w) / 2 > 0 ? (tex_w - ink_w) / 2 : 0;
        const int put_y = (tex_h - ink_h) / 2 > 0 ? (tex_h - ink_h) / 2 : 0;

        // drawText computes v0 = gm.v + (ascent - maxy)*ss, placing the top of
        // the glyph box at y + (ascent - box_h).  Ink is copied at put_y inside
        // that box, so gm.v works out to the cell's top row.
        const int box_top_off = (int)gi.font_ascent_ - box_h;
        const int copy_y = cell_y + (box_top_off > 0 ? box_top_off : 0) * ss + put_y;

        if(s && ink_w > 0 && ink_h > 0) {
            const unsigned char* base = (const unsigned char*)s->pixels;
            for(int y = 0; y < ink_h; ++y) {
                const int dy = copy_y + y;
                if(dy < cell_y || dy >= cell_y + ZH_CELL || dy < 0 || dy >= H)
                    continue;
                unsigned char* row = &pixels[((size_t)dy * W) * 4];
                for(int x = 0; x < ink_w; ++x) {
                    const int dx = cell_x + put_x + x;
                    if(dx < cell_x || dx >= cell_x + ZH_CELL || dx < 0 || dx >= W)
                        continue;
                    Uint32 px = *(const Uint32*)(base + (size_t)(ink_y0 + y) * s->pitch
                                                 + (size_t)(ink_x0 + x) * 4);
                    Uint8 rr, gg, bb, aa;
                    SDL_GetRGBA(px, s->format, &rr, &gg, &bb, &aa);
                    row[dx * 4 + 0] = aa;   // shader samples mask.xxxx (R)
                    row[dx * 4 + 1] = aa;
                    row[dx * 4 + 2] = aa;
                    row[dx * 4 + 3] = 255;
                }
            }
            SDL_FreeSurface(s);
        } else if(s) {
            SDL_FreeSurface(s);
        }

        gosGlyphMetrics& gm = gi.glyphs_[slot];
        gm.minx = 0; gm.maxx = box_w; gm.miny = 0; gm.maxy = box_h;
        gm.advance = adv;
        gm.valid = 1;
        gm.u = (uint32_t)(cell_x + put_x);
        // Ink top row is copy_y; gm.v must make iv0 = copy_y for
        // iv0 = gm.v + (ascent - box_h)*ss.  That collapses to cell_y.
        gm.v = (uint32_t)cell_y;
        if(slot >= ascii_count)
            gi.cp_map_[cp] = (uint32_t)slot;
    }
    TTF_CloseFont(font);

    // 18-byte uncompressed 32-bit TGA, origin bottom-left (attrib = 0)
    unsigned char hdr[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                             (unsigned char)(W & 0xFF), (unsigned char)(W >> 8),
                             (unsigned char)(H & 0xFF), (unsigned char)(H >> 8),
                             32, 0};
    tga.assign(hdr, hdr + 18);
    tga.reserve(18 + (size_t)W * H * 4);
    for(int y = H - 1; y >= 0; --y) {
        const unsigned char* row = &pixels[(size_t)y * W * 4];
        for(int x = 0; x < W; ++x) {
            tga.push_back(row[x * 4 + 2]); // B
            tga.push_back(row[x * 4 + 1]); // G
            tga.push_back(row[x * 4 + 0]); // R
            tga.push_back(row[x * 4 + 3]); // A
        }
    }
    if(getenv("MC2_ZH_DUMP")) {
        FILE* dump = fopen("zh_atlas_dump.tga", "wb");
        if(dump) {
            fwrite(&tga[0], 1, tga.size(), dump);
            fclose(dump);
        }
    }
    SPEW(("ZH", "runtime atlas %dx%d, %d glyphs, %d cjk\n", W, H, total, extra));
    return true;
}

gosFont* gosFont::load(const char* fontFile) {

    char fname[256];
    char dir[256];
    _splitpath(fontFile, NULL, dir, fname, NULL);

    // MC2_ZH also switches to the CJK-enhanced atlases built by
    // tools_zh/build_zh_font.py.  Without it the stock fonts are untouched.
    char atlas_name[300];
    const char* zh_env = getenv("MC2_ZH");
    if(zh_env && *zh_env && strcmp(zh_env, "0") != 0)
        S_snprintf(atlas_name, sizeof(atlas_name), "zh_%s", fname);
    else
        S_snprintf(atlas_name, sizeof(atlas_name), "%s", fname);

    if(zh_env && *zh_env && strcmp(zh_env, "0") != 0) {
        std::set<uint32_t> cps;
        zhCollectDictionaryCodepoints(cps);
        const char* ttf = getenv("MC2_ZH_FONT");
        if(!ttf || !*ttf)
            ttf = "C:/Windows/Fonts/msyhbd.ttc";   // bold: stock msyh is too thin at 8px UI scale
        int px = 18;
        const char* sz = getenv("MC2_ZH_SIZE");
        if(sz && *sz) {
            px = atoi(sz);
        } else {
            // Derive the pixel size from the stock font name (AgencyFB17 ->
            // 17, ArialNarrow8 -> 8).  English keeps each size in its own
            // .glyph atlas; forcing every font to one TTF size made the
            // small copyright text overflow the menu.
            const char* digits = NULL;
            for(const char* p = fname; *p; ++p) {
                if(*p >= '0' && *p <= '9') {
                    digits = p;
                    while(*(p+1) >= '0' && *(p+1) <= '9') ++p;
                }
            }
            if(digits)
                px = atoi(digits);
            else if(fname[0] & 0x80)
                px = 12;   // localized DLL fonts: small legal/copyright text
        }
        if(px < 6 || px > 40)
            px = 18;

        // ZH_PATCH: try a list of common Chinese Windows fonts.  If the
        // hard-coded path does not exist on the tester's machine, the old code
        // silently fell back to the English .glyph atlas and every Chinese
        // character became blank -- exactly the "large-scale missing glyphs"
        // report.  Keep the explicit MC2_ZH_FONT override first, then probe
        // well-known fonts by their real filesystem names (not localized names).
        const char* candidates[16];
        int ncand = 0;
        if(ttf && *ttf) candidates[ncand++] = ttf;                 // MC2_ZH_FONT override
        const char* kDefaultFonts[] = {
            "C:/Windows/Fonts/msyhbd.ttc",   // Microsoft YaHei Bold
            "C:/Windows/Fonts/msyh.ttc",     // Microsoft YaHei
            "C:/Windows/Fonts/simhei.ttf",   // SimHei
            "C:/Windows/Fonts/simsun.ttc",   // SimSun
            "C:/Windows/Fonts/mingliub.ttc", // PMingLiU / 新細明體
            "C:/Windows/Fonts/msjh.ttc"      // Microsoft JhengHei
        };
        for(unsigned i = 0; i < sizeof(kDefaultFonts)/sizeof(kDefaultFonts[0]); ++i)
            candidates[ncand++] = kDefaultFonts[i];

        std::vector<unsigned char> tga;
        gosGlyphInfo dyn;
        bool built = false;
        const char* usedFont = ttf;
        for(int ci = 0; ci < ncand; ++ci) {
            FILE* fp = fopen(candidates[ci], "rb");
            if(!fp)
                continue;                       // font not present on this machine
            fclose(fp);
            tga.clear();
            if(zhBuildRuntimeAtlas(candidates[ci], px, cps, tga, dyn)) {
                built = true;
                usedFont = candidates[ci];
                break;
            }
        }
        fprintf(stderr, "ZH_BUILD_V5 font=%s px=%d cps=%u built=%d\n",
                built ? usedFont : "(none)", px, (unsigned)cps.size(), (int)built);
        if(built) {
            gosTexture* ptex = new gosTexture(gos_Texture_Alpha, NULL, 0,
                                              tga.empty() ? NULL : &tga[0],
                                              (DWORD)tga.size(), true);
            if(ptex && ptex->createHardwareTexture()) {
                gosFont* font = new gosFont();
                font->tex_id_ = gos_GetRenderer()->addTexture(ptex);
                font->gi_ = dyn;
                font->font_name_ = new char[strlen(fname) + 1];
                strcpy(font->font_name_, fname);
                font->font_id_ = new char[strlen(fontFile) + 1];
                strcpy(font->font_id_, fontFile);
                return font;
            }
            delete ptex;
        }
    }

    const char* tex_ext = ".bmp";
    const char* glyph_ext = ".glyph";

    const size_t textureNameSize = strlen(atlas_name) + sizeof('/') + strlen(dir) + strlen(tex_ext) + 1;
    char* textureName = new char[textureNameSize];
	memset(textureName, 0, textureNameSize);

	const size_t glyphNameSize = strlen(atlas_name) + sizeof('/') + strlen(dir) + strlen(glyph_ext) + 1;
    char* glyphName = new char[glyphNameSize];
	memset(glyphName, 0, glyphNameSize);

    uint32_t formatted_len = S_snprintf(textureName, textureNameSize, "%s/%s%s", dir, atlas_name, tex_ext);
	gosASSERT(formatted_len <= textureNameSize - 1);

    formatted_len = S_snprintf(glyphName, glyphNameSize, "%s/%s%s", dir, atlas_name, glyph_ext);
	gosASSERT(formatted_len <= glyphNameSize - 1);

    gosTexture* ptex = new gosTexture(gos_Texture_Alpha, textureName, 0, NULL, 0, false);
    DWORD tex_id = INVALID_TEXTURE_ID;
    // STOP only logs: do not register a texture that never got created, its
    // Texture::type_ is unset and binding it indexes textureType[] with it
    if(!ptex || !ptex->createHardwareTexture()) {
        STOP(("Failed to create font texture: %s\n", textureName));
        delete ptex;
    } else {
        tex_id = gos_GetRenderer()->addTexture(ptex);
    }

    gosFont* font = new gosFont();
    if(!gos_load_glyphs(glyphName, font->gi_)) {
        delete font;
        STOP(("Failed to load font glyphs: %s\n", glyphName));
        return NULL;
    }

    font->font_name_ = new char[strlen(fname) + 1];
    strcpy(font->font_name_, fname);

    font->font_id_ = new char[strlen(fontFile) + 1];
    strcpy(font->font_id_, fontFile);

    font->tex_id_ = tex_id;

    delete[] textureName;
    delete[] glyphName;

    return font;

}

uint32_t gosFont::destroy(gosFont* font) {
    uint32_t rc = font->decRef();
    if(0 == rc) {
        delete font;
    }

    return rc;
}

int gosFont::glyphIndex(int c) const
{
    std::map<uint32_t, uint32_t>::const_iterator it = gi_.cp_map_.find((uint32_t)c);
    if(it != gi_.cp_map_.end())
        return (int)it->second;

    // ZH_PATCH: a CJK atlas packs slots as [ASCII 32..126][sorted dictionary
    // codepoints].  Only the CJK half is in cp_map_; ASCII always occupies
    // slots 0..94 (c - 32).  The old unconditional c-start_glyph_ fallback is
    // wrong for such an atlas: any codepoint absent from the dictionary
    // (cp1252 garbage like U+009E / U+00B5 coming from a string outside the
    // zh table) lands on an unrelated CJK slot and renders stray glyphs such
    // as "大付也七" in the encyclopedia.  For a mapped atlas, only trust ASCII
    // as a computed offset; everything else must be an exact cp_map_ hit.
    if(!gi_.cp_map_.empty()) {
        if(c >= 32 && c < 127)
            return c - 32;
        // ZH_DIAG: report each unmapped codepoint exactly once so run_*.log
        // tells us what is actually missing at runtime (no game launch needed
        // on our side; the tester just sends the log).
        {
            static std::set<uint32_t> s_zhReportedMissing;
            uint32_t u = (uint32_t)c;
            if(u >= 0x80 && s_zhReportedMissing.insert(u).second) {
                std::map<uint32_t, uint32_t>::const_iterator fb = gi_.cp_map_.find(0xFFFD);
                fprintf(stderr, "ZH_MISS: unmapped codepoint U+%04X -> %s\n", u,
                        fb != gi_.cp_map_.end() ? "replacement box" : "BLANK (slot 0)");
            }
        }
        std::map<uint32_t, uint32_t>::const_iterator fb = gi_.cp_map_.find(0xFFFD);
        if(fb != gi_.cp_map_.end())
            return (int)fb->second;   // visible replacement box, not blank
        return -1;
    }

    int pos = c - (int)gi_.start_glyph_;
    if(pos < 0 || pos >= (int)gi_.num_glyphs_)
        return -1;
    return pos;
}

void gosFont::getCharUV(int c, uint32_t* u, uint32_t* v) const {

    gosASSERT(u && v);

    int pos = glyphIndex(c);
    if(pos < 0) {
        *u = *v = 0;
        return;
    }

    *u = gi_.glyphs_[pos].u;
    *v = gi_.glyphs_[pos].v;
}

int gosFont::getCharAdvance(int c) const
{
    int pos = glyphIndex(c);
    if(pos < 0)
        return getMaxCharWidth();

    return gi_.glyphs_[pos].advance;
}

const gosGlyphMetrics& gosFont::getGlyphMetrics(int c) const {
    int pos = glyphIndex(c);
    if(pos < 0)
        pos = 0;

    return gi_.glyphs_[pos];
}




////////////////////////////////////////////////////////////////////////////////
// graphics
//
void _stdcall gos_DrawLines(gos_VERTEX* Vertices, int NumVertices)
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->drawLines(Vertices, NumVertices);
}
void _stdcall gos_DrawPoints(gos_VERTEX* Vertices, int NumVertices)
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->drawPoints(Vertices, NumVertices);
}

bool g_disable_quads = true;
void _stdcall gos_DrawQuads(gos_VERTEX* Vertices, int NumVertices)
{
    gosASSERT(g_gos_renderer);
    if(g_disable_quads == false )
        g_gos_renderer->drawQuads(Vertices, NumVertices);
}
void _stdcall gos_DrawTriangles(gos_VERTEX* Vertices, int NumVertices)
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->drawTris(Vertices, NumVertices);
}

void __stdcall gos_GetViewport( float* pViewportMulX, float* pViewportMulY, float* pViewportAddX, float* pViewportAddY )
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->getViewportTransform(pViewportMulX, pViewportMulY, pViewportAddX, pViewportAddY);
}

HGOSFONT3D __stdcall gos_LoadFont( const char* FontFile, DWORD StartLine/* = 0*/, int CharCount/* = 256*/, DWORD TextureHandle/*=0*/)
{

    gosFont* font = gos_GetRenderer()->findFont(FontFile);
    if(!font) {
        font = gosFont::load(FontFile);
        gos_GetRenderer()->addFont(font);
    } else {
        font->addRef();
    }

    return font;
}

void __stdcall gos_DeleteFont( HGOSFONT3D FontHandle )
{
    gosASSERT(FontHandle);
    gosFont* font = FontHandle;
    gos_GetRenderer()->deleteFont(font);
}

DWORD __stdcall gos_NewEmptyTexture( gos_TextureFormat Format, const char* Name, DWORD HeightWidth, DWORD Hints/*=0*/, gos_RebuildFunction pFunc/*=0*/, void *pInstance/*=0*/)
{
    int w = HeightWidth;
    int h = HeightWidth;
    if(HeightWidth&0xffff0000)
    {
        h = HeightWidth >> 16;
        w = HeightWidth & 0xffff;
    }
    gosTexture* ptex = new gosTexture(Format, Hints, w, h, Name);

    if(!ptex->createHardwareTexture()) {
        STOP(("Failed to create texture %s\n", Name ? Name : "(unnamed)"));
        return INVALID_TEXTURE_ID;
    }

    return g_gos_renderer->addTexture(ptex);
}
DWORD __stdcall gos_NewTextureFromMemory( gos_TextureFormat Format, const char* FileName, BYTE* pBitmap, DWORD Size, DWORD Hints/*=0*/, gos_RebuildFunction pFunc/*=0*/, void *pInstance/*=0*/)
{
    gosASSERT(pFunc == 0);

    gosTexture* ptex = new gosTexture(Format, FileName, Hints, pBitmap, Size, true);
    if(!ptex->createHardwareTexture()) {
        STOP(("Failed to create texture %s\n", FileName ? FileName : "(unnamed)"));
        return INVALID_TEXTURE_ID;
    }

    return g_gos_renderer->addTexture(ptex);
}

DWORD __stdcall gos_NewTextureFromFile( gos_TextureFormat Format, const char* FileName, DWORD Hints/*=0*/, gos_RebuildFunction pFunc/*=0*/, void *pInstance/*=0*/)
{
    gosTexture* ptex = new gosTexture(Format, FileName, Hints, NULL, 0, false);
    if(!ptex->createHardwareTexture()) {
        STOP(("Failed to create texture %s\n", FileName ? FileName : "(unnamed)"));
        return INVALID_TEXTURE_ID;
    }
    return g_gos_renderer->addTexture(ptex);
}
void __stdcall gos_DestroyTexture( DWORD Handle )
{
    g_gos_renderer->drawMerged();
    g_gos_renderer->deleteTexture(Handle);
}

void __stdcall gos_LockTexture( DWORD Handle, DWORD MipMapSize, bool ReadOnly, TEXTUREPTR* TextureInfo )
{
    g_gos_renderer->drawMerged();
    // TODO: does not really locks texture
    
    // not implemented yet
    gosASSERT(MipMapSize == 0);
    int mip_level = 0; //func(MipMapSize);

    // No texture (the texture manager hands out 0 for one it could not
    // load, e.g. a mod's oversized art): report an empty 0x0 one, as most
    // callers only read the width
    if (Handle == INVALID_TEXTURE_ID) {
        memset(TextureInfo, 0, sizeof(*TextureInfo));
        return;
    }

    gosTextureInfo info;
    int pitch = 0;
    gosTexture* ptex = g_gos_renderer->getTexture(Handle);
    ptex->getTextureInfo(&info);
    BYTE* pdata = ptex->Lock(mip_level, ReadOnly, &pitch);

    TextureInfo->pTexture = (DWORD*)pdata;
    TextureInfo->Width = info.width_;
    TextureInfo->Height = info.height_;
    TextureInfo->Pitch = pitch;
    TextureInfo->Type = info.format_;

    //gosASSERT(0 && "Not implemented");
}

void __stdcall gos_UnLockTexture( DWORD Handle )
{
    g_gos_renderer->drawMerged();
    if (Handle == INVALID_TEXTURE_ID)
        return;
    gosTexture* ptex = g_gos_renderer->getTexture(Handle);
    ptex->Unlock();

    //gosASSERT(0 && "Not implemented");
}

void __stdcall gos_UpdateTexture( DWORD Handle, unsigned char* data, DWORD size) {
    gosTexture* ptex = g_gos_renderer->getTexture(Handle);
    ptex->Update(data, size);
}

void __stdcall gos_PushRenderStates()
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->pushRenderStates();
} 

void __stdcall gos_PopRenderStates()
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->popRenderStates();
}

void __stdcall gos_RenderIndexedArray( gos_VERTEX* pVertexArray, DWORD NumberVertices, WORD* lpwIndices, DWORD NumberIndices )
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->drawIndexedTris(pVertexArray, NumberVertices, lpwIndices, NumberIndices);
}

void __stdcall gos_RenderIndexedArray( gos_VERTEX_2UV* pVertexArray, DWORD NumberVertices, WORD* lpwIndices, DWORD NumberIndices )
{
   gosASSERT(0 && "not implemented");
}

void __stdcall gos_RenderIndexedArray(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl, const float* mvp)
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->drawIndexedTris(ib, vb, vdecl, mvp);
}

void __stdcall gos_RenderIndexedArray(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl)
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->drawIndexedTris(ib, vb, vdecl);
}

void __stdcall gos_ApplyRenderStates()
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->applyRenderStates();
}

void __stdcall gos_RenderIndexedArrayBatched(HGOSBUFFER ib, HGOSBUFFER vb, HGOSVERTEXDECLARATION vdecl)
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->drawBatched(ib, vb, vdecl);
}

void __stdcall gos_EndIndexedArrayBatch()
{
    gosMesh::endBatch();
}

void __stdcall gos_SetRenderState( gos_RenderState RenderState, int Value )
{
    gosASSERT(g_gos_renderer);
    // gos_BlendDecal mode is not suported (currently texture color always modulated with vertex color)
    //gosASSERT(RenderState!=gos_State_TextureMapBlend || (Value == gos_BlendDecal));
    g_gos_renderer->setRenderState(RenderState, Value);
}

void __stdcall gos_SetScreenMode( DWORD Width, DWORD Height, DWORD bitDepth/*=16*/, DWORD Device/*=0*/, bool disableZBuffer/*=0*/, bool AntiAlias/*=0*/, bool RenderToVram/*=0*/, bool GotoFullScreen/*=0*/, int DirtyRectangle/*=0*/, bool GotoWindowMode/*=0*/, bool EnableStencil/*=0*/, DWORD Renderer/*=0*/)
{
    gosASSERT(g_gos_renderer);
    gosASSERT((GotoFullScreen && !GotoWindowMode) || (!GotoFullScreen&&GotoWindowMode) || (!GotoFullScreen&&!GotoWindowMode));

    // -autoexit / -bench runs are always windowed at the game resolution.
    // Full screen scales the frame to the desktop, so the pixel count (and
    // bench screenshots) would depend on the display; and with no window
    // manager (Xvfb) SDL reports the screen size as the drawable while the
    // window stays at the game size, so frames came out cropped.
    if(gos_IsAutomatedRun())
        GotoFullScreen = false;

    g_gos_renderer->setScreenMode(Width, Height, bitDepth, GotoFullScreen, AntiAlias);
}

void __stdcall gos_SetupViewport( bool FillZ, float ZBuffer, bool FillBG, DWORD BGColor, float top, float left, float bottom, float right, bool ClearStencil/*=0*/, DWORD StencilValue/*=0*/)
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->setupViewport(FillZ, ZBuffer, FillBG, BGColor, top, left, bottom, right, ClearStencil, StencilValue);
}


void __stdcall gos_SetRenderViewport(float x, float y, float w, float h)
{
    gosASSERT(g_gos_renderer);
	//glViewport(x, y, w, h);
	g_gos_renderer->setRenderViewport(vec4(x, y, w, h));
}

vec4 __stdcall gos_GetRenderViewport() {
    gosASSERT(g_gos_renderer);
	return g_gos_renderer->getRenderViewport();
}

// -stereo: once a run of merged draws is out, changing the GL viewport between
// eyes is enough; draw_screen() resets it to the whole window every frame
void __stdcall gos_SetStereoEye(int eye)
{
    g_gos_renderer->drawMerged();
    // VR: behind the world, the background gos_SetupViewport was given (in a
    // mission, the fog colour the world fades to)
    const vec3 background = uint32_to_vec4(g_gos_renderer->getClearColorValue()).zyx();
    gos_xr::setEyeClearColor(background.x, background.y, background.z);
    // VR: the eye's own image (its size, its viewport); a phone's tabletop:
    // the window, behind the camera image
    const bool xrEye = gos_xr::bindEye(eye);
    if(xrEye || gos_ar::bindEye(eye)) {
        int width, height;
        float scale_x, scale_y;
        if(xrEye)
            gos_xr::eyeImageSize(eye, width, height);
        else
            gos_ar::eyeImageSize(eye, width, height);
        vr_eye::overlayTextScale(Environment.screenWidth, Environment.screenHeight, width, height, scale_x, scale_y);
        g_gos_renderer->setEyeTextScale(scale_x, scale_y);
        return;
    }
    g_gos_renderer->setEyeTextScale(0.0f, 0.0f);
    int vp[4];
    // the game camera again: the window's viewport (on a phone, the game's
    // shape fitted into it)
    if(eye < 0)
        gos_GetWindowViewport(vp);
    else
        stereo::eyeViewport(eye, Environment.drawableWidth, Environment.drawableHeight, vp);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
}

int __stdcall gos_GetVREyeViews(gosVREyeView views[2])
{
    const int eyes = gos_xr::eyeViews(views);
    return eyes ? eyes : gos_ar::eyeViews(views);
}

bool __stdcall gos_IsVR()
{
    // MC2_VR_PATHS=1: a flat game takes the VR render paths too (GPU meshes,
    // distance-only culling, the whole terrain window), to compare them with
    // the flat paths on a desktop; not for playing
    static const bool forced = getenv("MC2_VR_PATHS") && getenv("MC2_VR_PATHS")[0] == '1';
    // a phone's tabletop takes them too: the camera goes anywhere
    return forced || gos_xr::active() || gos_ar::active();
}

// Phones and tablets (MOBILE.md, aspect ratio): the window is the whole
// screen, whatever its shape. A mission runs at the screen's shape
// (gos_PhoneResolution) and fills it; the menus' 4:3 screens are fitted into
// it with black bars (gos_GetWindowViewport), not stretched.
#if defined(__ANDROID__) && !defined(MC2_OPENXR)
static const bool kFitScreenShape = true;
#else
static const bool kFitScreenShape = false;
#endif

bool __stdcall gos_PhoneResolution(int* width, int* height)
{
    if(!kFitScreenShape || Environment.drawableWidth <= 0 || Environment.drawableHeight <= 0)
        return false;
    // the display's size while the window covers it: when this is first
    // asked the window may not have grown to the whole screen yet (the status
    // bar still shown), and a Pixel 9 got 1812x768 instead of 1724x768. In
    // split screen, the window's own (screenShape).
    int displayWidth = 0, displayHeight = 0;
    graphics::get_display_size(Environment.displayIndex, &displayWidth, &displayHeight);
    int screenWidth = 0, screenHeight = 0;
    screen_fit::screenShape(Environment.drawableWidth, Environment.drawableHeight,
            displayWidth, displayHeight, screenWidth, screenHeight);
    screen_fit::phoneResolution(screenWidth, screenHeight, *width, *height);
    return true;
}

void __stdcall gos_GetWindowViewport(int vp[4])
{
    if(kFitScreenShape) {
        screen_fit::fitViewport(Environment.drawableWidth, Environment.drawableHeight,
                Environment.screenWidth, Environment.screenHeight, vp);
        return;
    }
    vp[0] = 0;
    vp[1] = 0;
    vp[2] = Environment.drawableWidth;
    vp[3] = Environment.drawableHeight;
}

bool __stdcall gos_VRHeadset()
{
    return gos_xr::active();
}

bool __stdcall gos_VRHudDue()
{
    return gos_xr::hudDue();
}

bool __stdcall gos_PathsOnWorker()
{
    static const char* forced = getenv("MC2_PATH_WORKER");
    if(forced)
        return forced[0] == '1';
    return gos_xr::logicStep() > 0.0;
}

bool __stdcall gos_VRHudResting()
{
    return gos_xr::hudResting();
}

float __stdcall gos_GetVRFieldOfView()
{
    if(!gos_IsVR())
        return 0.0f;

    static const float forced = []() {
        const char* env = getenv("MC2_XR_FOV");
        if(!env)
            return -1.0f;
        const float value = vr_eye::parseGameFov(env);
        if(value < 0.0f)
            printf("[VR] MC2_XR_FOV=%s ignored: 0 or %g to %g\n", env, vr_eye::kMinGameFov, vr_eye::kMaxGameFov);
        return value;
    }();
    if(forced >= 0.0f)
        return forced;

    // The first eyes the headset gives, kept: there are none while the system
    // menu is up, and falling back would change what is in view every time.
    static bool haveEyes = false;
    static float leftFov[4], rightFov[4];
    if(!haveEyes) {
        gosVREyeView views[2];
        const int eyes = gos_GetVREyeViews(views);
        if(eyes < 1)
            return 100.0f;      // MC2_VR_PATHS=1 has no eyes to ask
        // a phone has one eye: it is both
        memcpy(leftFov, views[0].fov, sizeof(leftFov));
        memcpy(rightFov, views[eyes > 1 ? 1 : 0].fov, sizeof(rightFov));
        haveEyes = true;
    }
    // the window can change size during a mission
    const float heightOverWidth = Environment.screenWidth > 0 ?
        (float)Environment.screenHeight / (float)Environment.screenWidth : 0.0f;
    const float fov = vr_eye::gameFieldOfView(leftFov, rightFov, heightOverWidth);
    static float logged = 0.0f;
    if(fov != logged) {
        const float toDegrees = 180.0f / 3.14159265f;
        printf("[VR] eyes: left %.1f %.1f %.1f %.1f, right %.1f %.1f %.1f %.1f degrees; game camera %.1f degrees\n",
                leftFov[0] * toDegrees, leftFov[1] * toDegrees, leftFov[2] * toDegrees, leftFov[3] * toDegrees,
                rightFov[0] * toDegrees, rightFov[1] * toDegrees, rightFov[2] * toDegrees, rightFov[3] * toDegrees,
                fov);
        logged = fov;
    }
    return fov;
}

bool __stdcall gos_GetVRHead(float orientation[4])
{
    static const bool follows = !(getenv("MC2_XR_FOLLOW") && getenv("MC2_XR_FOLLOW")[0] == '0');
    // the tabletop: the head walks round the battle, the game camera stays
    if(!follows || !gos_IsVR() || gos_GetVRTabletop())
        return false;

    // kept when there are no eyes (the system menu) and through a click or a
    // drag: the pointer holds still on the game's screen then, and the game
    // would take a screen that turned under it for a move, so for a drag
    static bool haveHead = false;
    static float head[4];
    gosVREyeView views[2];
    if(!gos_xr::pointerPulled() && gos_GetVREyeViews(views) == 2) {
        memcpy(head, views[0].orientation, sizeof(head));
        haveHead = true;
    } else if(!haveHead) {
        // MC2_VR_PATHS=1 has no head: only a fixed pose turns the camera, the
        // desktop test of all this
        const char* pose = getenv("MC2_XR_POSE");
        if(!pose || !vr_eye::parseHeadPose(pose, head))
            return false;
        haveHead = true;
    }
    memcpy(orientation, head, sizeof(head));
    return true;
}

bool __stdcall gos_GetVRKeepGamePitch()
{
    static const bool keep = getenv("MC2_VR_GAME_PITCH") && getenv("MC2_VR_GAME_PITCH")[0] == '1';
    // the tabletop is level with the real one
    return keep && !gos_GetVRTabletop();
}

bool __stdcall gos_VRPointerActive()
{
    return gos_xr::pointerActive() || gos_ar::active();
}

bool __stdcall gos_GetVRPointerRay(float position[3], float orientation[4])
{
    return gos_xr::pointerRay(position, orientation) || gos_ar::pointerRay(position, orientation);
}

void __stdcall gos_SetVRWorldPointer(bool valid, float x, float y, float metres)
{
    gos_xr::setWorldPointer(valid, x, y, metres);
    gos_ar::setWorldPointer(valid, x, y);
}

bool __stdcall gos_GetVRTouchPoint(float* x, float* y)
{
    return x && y && gos_ar::touchPoint(*x, *y);
}

void __stdcall gos_VRMissionTakesOrders()
{
    gos_xr::missionTakesOrders();
}

bool __stdcall gos_VRPickLog()
{
    static const bool log = getenv("MC2_XR_PICK_LOG") && getenv("MC2_XR_PICK_LOG")[0] == '1';
    return log;
}

float __stdcall gos_GetVRWorldScale()
{
    if(gos_xr::tabletop())
        return gos_xr::tableScale();
    if(gos_ar::active())
        return gos_ar::tableScale();
    static const float scale = getenv("MC2_VR_SCALE") ? (float)atof(getenv("MC2_VR_SCALE")) : 1.0f;
    return scale > 0.0f ? scale : 1.0f;
}

bool __stdcall gos_GetVRTabletop()
{
    return gos_xr::tabletop() || gos_ar::active();
}

bool __stdcall gos_VRTabletopAvailable()
{
    return gos_xr::tabletopAvailable();
}

void __stdcall gos_SetVRTabletop(bool on)
{
    gos_xr::setTabletop(on);
}

bool __stdcall gos_VRTabletopByDefault()
{
    const char* table = getenv("MC2_XR_TABLE");
    return table && table[0] == '1';
}

const mat4& __stdcall gos_GetProjection() {
    gosASSERT(g_gos_renderer);
	return g_gos_renderer->getProj2Screen();
}


void __stdcall gos_TextDraw( const char *Message, ... )
{

	if (!Message || !strlen(Message)) {
        SPEW(("GRAPHICS", "Trying to draw zero legth string\n"));
        return;
    }

	va_list	ap;
    va_start(ap, Message);

    static const int MAX_TEXT_LEN = 4096;
	char text[MAX_TEXT_LEN] = {0};

	vsnprintf(text, MAX_TEXT_LEN - 1, Message, ap);

	size_t len = strlen(text);
	text[len] = '\0';

    va_end(ap);

    gosASSERT(g_gos_renderer);
    g_gos_renderer->drawText(text);
}

void __stdcall gos_TextDrawBackground( int Left, int Top, int Right, int Bottom, DWORD Color )
{
    // TODO: Is it correctly Implemented?
    gosASSERT(g_gos_renderer);

    //PAUSE((""));

    gos_VERTEX v[4];
    v[0].x = (float)Left;
    v[0].y = (float)Top;
    v[0].z = 0;
	v[0].rhw = 1.0f; // the vertex shader divides gl_Position by it
	v[0].argb = Color;
	v[0].frgb = 0;
	v[0].u = 0;	
	v[0].v = 0;	
    memcpy(&v[1], &v[0], sizeof(gos_VERTEX));
    memcpy(&v[2], &v[0], sizeof(gos_VERTEX));
    memcpy(&v[3], &v[0], sizeof(gos_VERTEX));
    v[1].x = (float)Right;
    v[1].u = 1.0f;

    v[2].x = (float)Right;
    v[2].y = (float)Bottom;
    v[2].u = 1.0f;
    v[2].v = 0.0f;

    v[1].y = (float)Bottom;
    v[1].v = 1.0f;

    if(g_disable_quads == false )
        g_gos_renderer->drawQuads(v, 4);
}

void __stdcall gos_TextSetAttributes( HGOSFONT3D FontHandle, DWORD Foreground, float Size, bool WordWrap, bool Proportional, bool Bold, bool Italic, DWORD WrapType/*=0*/, bool DisableEmbeddedCodes/*=0*/)
{
    gosASSERT(g_gos_renderer);

    gosTextAttribs& ta = g_gos_renderer->getTextAttributes();
    ta.FontHandle = FontHandle;
    ta.Foreground = Foreground;
    ta.Size = Size;
    ta.WordWrap = WordWrap;
    ta.Proportional = Proportional;
    ta.Bold = Bold;
    ta.Italic = Italic;
    ta.WrapType = WrapType;
    ta.DisableEmbeddedCodes = DisableEmbeddedCodes;
}

void __stdcall gos_TextSetPosition( int XPosition, int YPosition )
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->setTextPos(XPosition, YPosition);
}

void __stdcall gos_TextSetPositionFloat( float XPosition, float YPosition )
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->setTextPosFloat(XPosition, YPosition);
}

void __stdcall gos_GetEyeMarkerScale( float* x, float* y )
{
    gosASSERT(g_gos_renderer);
    const float scale_x = g_gos_renderer->getEyeTextScaleX();
    *x = scale_x > 0.0f ? scale_x * vr_eye::kOverlayMarkerShareX : 1.0f;
    *y = scale_x > 0.0f ? g_gos_renderer->getEyeTextScaleY() : 1.0f;
}

void __stdcall gos_TextSetRegion( int Left, int Top, int Right, int Bottom )
{
    gosASSERT(g_gos_renderer);
    g_gos_renderer->setTextRegion(Left, Top, Right, Bottom);
}

// ZH_PATCH: UTF-8-aware wrapped line count for GUI layout.  The stock
// aFont::height() re-wrapped text with isleadbyte/_mbsinc, which loops forever
// on UTF-8 Chinese and disagrees with drawText's wrapping.  Reuse the same
// findTextBreak/calcTextHeight the renderer draws with, so both agree.
unsigned long __stdcall gos_TextWrappedLineCount( const char *text, int regionWidth )
{
    if(!text || !*text)
        return 1;
    if(regionWidth < 1)
        return 1;
    if(!g_gos_renderer)
        return 1;

    const gosTextAttribs& ta = g_gos_renderer->getTextAttributes();
    const gosFont* font = ta.FontHandle;
    if(!font)
        return 1;

    int count = (int)strlen(text);
    int lines = calcTextHeight(text, count, font, regionWidth);
    return lines > 0 ? (unsigned long)lines : 1UL;
}

void __stdcall gos_TextStringLength( DWORD* Width, DWORD* Height, const char *fmt, ... )
{
    gosASSERT(Width && Height);

    if(!fmt) {
        SPEW(("GRAPHICS", "No text to calculate length!"));
        *Width = 1;
        *Height = 1;
        return;
    }

    const int   MAX_TEXT_LEN = 4096;
	char        text[MAX_TEXT_LEN] = {0};
	va_list	    ap;

    va_start(ap, fmt);
	vsnprintf(text, MAX_TEXT_LEN - 1, fmt, ap);
    va_end(ap);

	size_t len = strlen(text);
    text[len] = '\0';

    const gosTextAttribs& ta = g_gos_renderer->getTextAttributes();
    const gosFont* font = ta.FontHandle;
    gosASSERT(font);

    int num_newlines = 0;
    int max_width = 0;
    int cur_width = 0;
    const char* txtptr = text;

    const int total_len = (int)strlen(text);
    int off = 0;
    while(off < total_len) {
        int step = 0;   // see findTextBreak(): zhUtf8Next advances it itself
        const uint32_t cp = zhUtf8Next(text + off, total_len - off, step);
        if(cp == '\n') {
            num_newlines++;
            max_width = max_width > cur_width ? max_width : cur_width;
            cur_width = 0;
        } else {
            cur_width += font->getCharAdvance((int)cp);
        }
        off += step;
    }
    max_width = max_width > cur_width ? max_width : cur_width;

    // in an eye, as drawText will draw it (callers centre text with this)
    const float eye_scale_x = g_gos_renderer->getEyeTextScaleX();
    const float eye_scale_y = g_gos_renderer->getEyeTextScaleY();
    const int full_height = (num_newlines + 1) * font->getMaxCharHeight();
    *Width = eye_scale_x > 0.0f ? (DWORD)((float)max_width * eye_scale_x) : max_width;
    *Height = eye_scale_x > 0.0f ? (DWORD)((float)full_height * eye_scale_y) : full_height;
}

////////////////////////////////////////////////////////////////////////////////
size_t __stdcall gos_GetMachineInformation( MachineInfo mi, int Param1/*=0*/, int Param2/*=0*/, int Param3/*=0*/, int Param4/*=0*/)
{
    // TODO:
    if(mi == gos_Info_GetDeviceLocalMemory)
        return 1024*1024*1024;
    if(mi == gos_Info_GetDeviceAGPMemory)
        return 512*1024*1024; 
    if (mi == gos_Info_CanMultitextureDetail)
        return true;
    if(mi == gos_Info_NumberDevices)
        return 1;
    if(mi == gos_Info_GetDeviceName)
        return (size_t)glGetString(GL_RENDERER);
    if(mi == gos_Info_ValidMode) {
        int xres = Param2;
        int yres = Param3;
        int bpp = Param4;
        return graphics::is_mode_supported(xres, yres, bpp) ? 1 : 0;
    }
    if(mi == gos_Info_GetIMECaretStatus)
        return 1;

    return 0;
}

int gos_GetWindowDisplayIndex()
{   
    gosASSERT(g_gos_renderer);
    
    return graphics::get_window_display_index(g_gos_renderer->getRenderContextHandle());
}

int gos_GetNumDisplayModes(int DisplayIndex)
{
    return graphics::get_num_display_modes(DisplayIndex);
}

bool gos_GetDisplayModeByIndex(int DisplayIndex, int ModeIndex, int* XRes, int* YRes, int* BitDepth)
{
    return graphics::get_display_mode_by_index(DisplayIndex, ModeIndex, XRes, YRes, BitDepth);
}


////////////////////////////////////////////////////////////////////////////////
// GPU Buffers management code
////////////////////////////////////////////////////////////////////////////////

GLenum getGLBufferType(gosBUFFER_TYPE type)
{
	GLenum t = -1;
	switch (type)
	{
		case gosBUFFER_TYPE::VERTEX: t = GL_ARRAY_BUFFER; break;
		case gosBUFFER_TYPE::INDEX: t = GL_ELEMENT_ARRAY_BUFFER; break;
		case gosBUFFER_TYPE::UNIFORM: t = GL_UNIFORM_BUFFER; break;

		default:
			gosASSERT(0 && "unknows buffer type");
	}
	return t;
}

GLenum getGLBufferUsage(gosBUFFER_USAGE usage)
{
	GLenum u = -1;
	switch (usage)
	{
		case gosBUFFER_USAGE::STREAM_DRAW: u = GL_STREAM_DRAW; break;
		case gosBUFFER_USAGE::STATIC_DRAW: u = GL_STATIC_DRAW; break;
		case gosBUFFER_USAGE::DYNAMIC_DRAW: u = GL_DYNAMIC_DRAW; break;

		default:
			gosASSERT(0 && "unknows buffer usage");
	}
	return u;
}



gosBuffer* __stdcall gos_CreateBuffer(gosBUFFER_TYPE type, gosBUFFER_USAGE usage, int element_size, uint32_t count, void* buffer_data)
{
	GLenum gl_target = getGLBufferType(type);
	GLenum gl_usage = getGLBufferUsage(usage);

	size_t buffer_size = element_size * count;
	GLuint buffer;
	glGenBuffers(1, &buffer);
	glBindBuffer(gl_target, buffer);
	glBufferData(gl_target, buffer_size, buffer_data, gl_usage);
	glBindBuffer(gl_target, 0);

	gosBuffer* pbuffer = new gosBuffer();
	pbuffer->buffer_ = buffer;
	pbuffer->element_size_ = element_size;
	pbuffer->count_ = count;
	pbuffer->type_ = type;
	pbuffer->usage_ = usage;

    gosASSERT(g_gos_renderer);
	g_gos_renderer->addBuffer(pbuffer);

	return pbuffer;
}

uint32_t gos_GetBufferSizeBytes(HGOSBUFFER buffer)
{
	gosASSERT(buffer);
    return buffer->element_size_ * buffer->count_;
}

void __stdcall gos_DestroyBuffer(gosBuffer* buffer)
{
	gosASSERT(buffer);
    gosASSERT(g_gos_renderer);
	bool rv = g_gos_renderer->deleteBuffer(buffer);
    (void)rv;
	delete buffer;
}

void __stdcall gos_BindBufferBase(gosBuffer* buffer, uint32_t slot)
{
	gosASSERT(buffer);

	GLenum gl_target = getGLBufferType(buffer->type_);
	glBindBufferBase(gl_target, slot, buffer->buffer_);
}

void __stdcall gos_UpdateBuffer(HGOSBUFFER buffer, void* data, size_t offset, size_t num_bytes)
{
	gosASSERT(buffer);
    gosASSERT(buffer->element_size_ * buffer->count_ >= num_bytes);
	GLenum gl_target = getGLBufferType(buffer->type_);
    glBindBuffer(gl_target, buffer->buffer_);
	glBufferData(gl_target, num_bytes, data, GL_DYNAMIC_DRAW);
    glBindBuffer(gl_target, 0);
}

HGOSVERTEXDECLARATION __stdcall gos_CreateVertexDeclaration(gosVERTEX_FORMAT_RECORD* records, int count)
{
	gosASSERT(records && count > 0);
    gosASSERT(g_gos_renderer);
	gosVertexDeclaration* vdecl = gosVertexDeclaration::create(records, count);
	g_gos_renderer->addVertexDeclaration(vdecl);
	return vdecl;
}

void __stdcall gos_DestroyVertexDeclaration(HGOSVERTEXDECLARATION vdecl)
{
	gosASSERT(vdecl);
    gosASSERT(g_gos_renderer);
	bool rv = g_gos_renderer->deleteVertexDeclaration(vdecl);
    (void)rv;
	gosVertexDeclaration::destroy(vdecl);

}

HGOSRENDERMATERIAL __stdcall gos_getRenderMaterial(const char* material)
{
	gosASSERT(material);
	gosASSERT(g_gos_renderer);
	return g_gos_renderer->getRenderMaterial(material);
}

void __stdcall gos_ApplyRenderMaterial(HGOSRENDERMATERIAL material)
{
	gosASSERT(material);
	g_gos_renderer->drawMerged();

	// apply() reads the GL error flag per uniform: what earlier draws left must
	// not be taken for its own, or dropped
	CHECK_GL_ERROR;

	material->apply();
	material->setSamplerUnit(gosMesh::s_tex1, 0);
	material->setSamplerUnit(gosMesh::s_tex2, 1);
	material->setSamplerUnit(gosMesh::s_tex3, 2);
}

void __stdcall gos_SetRenderMaterialParameterFloat4(HGOSRENDERMATERIAL material, const char* name, const float* v)
{
	gosASSERT(material);
	gosASSERT(v);
	material->getShader()->setFloat4(name, v);
}

void __stdcall gos_SetRenderMaterialParameterMat4(HGOSRENDERMATERIAL material, const char* name, const float* m)
{
	gosASSERT(material);
	gosASSERT(m);
	material->getShader()->setMat4(name, m);
}

HGOSMATERIALPARAM __stdcall gos_GetRenderMaterialParameter(HGOSRENDERMATERIAL material, const char* name)
{
	gosASSERT(material && name);
	return material->getShader()->findUniform(name);
}

void __stdcall gos_SetRenderMaterialParameterFloat4(HGOSMATERIALPARAM param, const float* v)
{
	gosASSERT(v);
	glsl_program::setUniformFloat4(param, v);
}

void __stdcall gos_SetRenderMaterialParameterMat4(HGOSMATERIALPARAM param, const float* m)
{
	gosASSERT(m);
	glsl_program::setUniformMat4(param, m);
}

void __stdcall gos_ApplyRenderMaterialParameters(HGOSRENDERMATERIAL material)
{
	gosASSERT(material);
	material->getShader()->applyUniforms();
}

void __stdcall gos_SetRenderMaterialUniformBlockBindingPoint(HGOSRENDERMATERIAL material, const char* name, uint32_t slot)
{
	gosASSERT(material && name);
	material->setUniformBlock(name, slot);
}

#include "gameos_graphics_debug.cpp"
